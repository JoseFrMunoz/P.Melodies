// SPDX-License-Identifier: AGPL-3.0-or-later
// Copyright (C) 2026 JoseFrMunoz
// This file is part of P.Melodies. See LICENSE for the full license text.
//
// Phase 3 tests of the saturation's modulation (§12 «Saturación: modulación»): the settings
// (connections, one level of slot modulation, bands added and removed), the module (bit for bit
// with sources but nothing connected, a follower on the sidechain ducking a band, a generator
// moving the drive, crossovers that keep their room, "Escuchar", the values the interface
// sees, sources that keep running across restarts) and real-time safety.

#include "AllocationTracker.h"
#include "Measurement.h"
#include "ModulationHelpers.h"
#include "TestHelpers.h"

#include "modules/sat/SaturationModule.h"

#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>

using namespace pm;
using namespace pmtest;
using namespace pm::sat::mod;
using pmtest::measure::fitSine;
using pmtest::measure::toDb;

namespace
{
/** A SaturationModule on its own, processed in blocks like the chain does, with a monitor. */
struct ModRig
{
    explicit ModRig (double rate = 48000.0, int block = 256, int channels = 2, int minimumOversampling = 0)
        : sampleRate (rate), blockSize (block)
    {
        module.setMinimumOversamplingIndex (minimumOversampling);
        module.setMonitor (&monitor);
        module.setAnalyzerListening (true); // the heard set: it publishes the live values
        module.prepare ({ rate, (juce::uint32) block, (juce::uint32) channels });
    }

    sat::Parameters& p() noexcept { return parameters.sat; }
    sat::BandParameters& band (int b) noexcept { return parameters.sat.bands[(size_t) b]; }
    Settings& m() noexcept { return parameters.sat.modulation; }

    juce::AudioBuffer<float> run (const juce::AudioBuffer<float>& input, const juce::AudioBuffer<float>* sidechain = nullptr,
                                  const std::function<void (int startSample)>& beforeBlock = {})
    {
        juce::AudioBuffer<float> output (input);
        for (int start = 0; start < output.getNumSamples(); start += blockSize)
        {
            const auto n = juce::jmin (blockSize, output.getNumSamples() - start);
            if (beforeBlock)
                beforeBlock (start);
            module.setParameters (parameters);
            auto block = juce::dsp::AudioBlock<float> (output).getSubBlock ((size_t) start, (size_t) n);
            if (sidechain != nullptr)
            {
                auto sc = juce::dsp::AudioBlock<const float> (*sidechain).getSubBlock ((size_t) start, (size_t) n);
                module.process (block, &sc);
            }
            else
            {
                module.process (block, nullptr);
            }
        }
        return output;
    }

    float destination (int index) const noexcept { return monitor.destinations[(size_t) index].load(); }
    float sourceOutput (int source) const noexcept { return monitor.sources[(size_t) source].output.load(); }

    sat::SaturationModule module;
    Monitor monitor;
    ModuleParameters parameters;
    double sampleRate;
    int blockSize;
};

/** The input delayed by the module latency (constant: that of its highest oversampling). */
juce::AudioBuffer<float> delayed (const juce::AudioBuffer<float>& input, int latency)
{
    juce::AudioBuffer<float> out (input.getNumChannels(), input.getNumSamples());
    out.clear();
    for (int ch = 0; ch < input.getNumChannels(); ++ch)
        for (int i = latency; i < input.getNumSamples(); ++i)
            out.setSample (ch, i, input.getSample (ch, i - latency));
    return out;
}

bool identical (const juce::AudioBuffer<float>& a, const juce::AudioBuffer<float>& b, int from = 0)
{
    for (int ch = 0; ch < a.getNumChannels(); ++ch)
        for (int i = from; i < a.getNumSamples(); ++i)
            if (a.getSample (ch, i) != b.getSample (ch, i))
                return false;
    return true;
}

float largestDifference (const juce::AudioBuffer<float>& a, const juce::AudioBuffer<float>& b, int from, int to)
{
    float d = 0.0f;
    for (int ch = 0; ch < a.getNumChannels(); ++ch)
        for (int i = from; i < to; ++i)
            d = juce::jmax (d, std::abs (a.getSample (ch, i) - b.getSample (ch, i)));
    return d;
}

void threeBands (sat::Parameters& p)
{
    p.numBands = 3;
    p.crossovers[0] = 200.0f;
    p.crossovers[1] = 2000.0f;
}

/** A sine whose amplitude changes at the given times (seconds → dB), for envelopes. */
juce::AudioBuffer<float> steppedSine (int channels, double seconds, double hz, double rate, const std::vector<std::pair<double, float>>& steps)
{
    auto out = makeSine (channels, (int) (seconds * rate), hz, rate, 1.0f);
    for (int i = 0; i < out.getNumSamples(); ++i)
    {
        auto db = -100.0f;
        for (const auto& [time, level] : steps)
            if (i >= (int) (time * rate))
                db = level;
        for (int ch = 0; ch < channels; ++ch)
            out.setSample (ch, i, out.getSample (ch, i) * std::pow (10.0f, db / 20.0f));
    }
    return out;
}

double unitToHz (float unit) { return dsp::sat::minCrossoverHz * std::pow (dsp::sat::maxCrossoverHz / dsp::sat::minCrossoverHz, (double) unit); }

/** Residual after the best sine at `hz`, relative to it (dB): how much the signal is distorted. */
double distortionDb (const juce::AudioBuffer<float>& x, int start, int end, double hz, double rate)
{
    const auto fit = fitSine (x.getReadPointer (0), start, end, hz, rate);
    double residual = 0.0;
    for (int i = start; i < end; ++i)
    {
        const auto model = fit.dc + fit.amplitude * std::sin (twoPi * hz * (i - start) / rate + fit.phase);
        residual += std::pow ((double) x.getSample (0, i) - model, 2.0);
    }
    return toDb (std::sqrt (2.0 * residual / (end - start)) / fit.amplitude);
}
} // namespace

//==============================================================================
TEST_CASE ("Modulation settings: connections, one level of slot modulation, removal", "[sat][mod][settings][phase3]")
{
    Settings m;
    CHECK_FALSE (m.hasSources());
    const auto ef = m.addSource (false);
    const auto eg = m.addSource (true);
    CHECK (ef == followerSource (0));
    CHECK (eg == generatorSource (0));
    CHECK (std::string (sourceName (ef)) == "Seguidor 1");
    CHECK (std::string (sourceName (eg)) == "Generador 1");
    for (int i = 1; i < maxFollowers; ++i)
        CHECK (m.addSource (false) == followerSource (i));
    CHECK (m.addSource (false) == -1); // four at most

    // Connecting: a new slot at 50 %, or the one that already exists.
    const auto drive = Target::forBand (1, BandTarget::drive);
    const auto k = m.connect (ef, drive);
    REQUIRE (k >= 0);
    CHECK (m.slots[(size_t) k].amount == Catch::Approx (0.5f));
    CHECK (m.connect (ef, drive) == k);
    CHECK (m.isBandModulated (1));
    CHECK_FALSE (m.isBandModulated (0));
    CHECK (m.connect (followerSource (3) + 0, Target::forCrossover (2)) >= 0);
    CHECK (m.connect (generatorSource (2), drive) == -1); // that generator does not exist

    // A slot can be modulated by another source, one level only, never by its own source.
    const auto meta = m.connect (eg, Target::forSlot (k));
    REQUIRE (meta >= 0);
    CHECK (m.connect (ef, Target::forSlot (k)) == -1);
    CHECK (m.connect (followerSource (1), Target::forSlot (meta)) == -1);

    // Off slots do not modulate.
    m.slots[(size_t) k].enabled = false;
    CHECK_FALSE (m.isTargetModulated (drive));
    m.slots[(size_t) k].enabled = true;

    // Removing a slot takes the slot that modulated it; removing a source takes all its slots.
    m.removeSlot (k);
    CHECK_FALSE (m.slots[(size_t) meta].exists);
    const auto k2 = m.connect (ef, drive);
    const auto meta2 = m.connect (eg, Target::forSlot (k2));
    REQUIRE (meta2 >= 0);
    m.removeSource (ef);
    CHECK (m.findSlot (ef, drive) == -1);
    CHECK_FALSE (m.slots[(size_t) meta2].exists);

    // Full: 32 slots.
    Settings full = fullModulation (6);
    int used = 0;
    for (const auto& s : full.slots)
        used += s.exists ? 1 : 0;
    CHECK (used == maxSlots);
    // No room for a new connection (an existing one is still found).
    const auto existing = full.findSlot (followerSource (0), Target::forBand (5, BandTarget::level));
    CHECK (full.connect (followerSource (0), Target::forBand (5, BandTarget::level)) == existing);
}

TEST_CASE ("Modulation settings: sanitising repairs anything", "[sat][mod][settings][phase3]")
{
    Settings m;
    m.followers[0].exists = true;
    m.followers[0].attackMs = std::numeric_limits<float>::quiet_NaN();
    m.followers[0].releaseMs = 1.0e9f;
    m.followers[0].input = 99;
    m.generators[1].exists = true;
    m.generators[1].sustain = -3.0f;
    m.generators[1].attackSlope = 7.0f;
    m.generators[1].releaseMs = -1.0f;
    m.slots[0] = { true, followerSource (0), Target::forBand (9, BandTarget::drive), 0.5f, false, true }; // no band 9
    m.slots[1] = { true, followerSource (2), Target::forCrossover (0), 0.5f, false, true };              // no follower 3
    m.slots[2] = { true, generatorSource (1), Target::forCrossover (1), 4.0f, true, true };
    m.slots[3] = { true, generatorSource (1), Target::forCrossover (1), 0.2f, false, true };              // duplicate
    m.slots[4] = { true, followerSource (0), Target::forSlot (4), 0.5f, false, true };                    // itself
    m.slots[5] = { true, followerSource (0), Target::forSlot (2), 0.5f, false, true };
    m.slots[6] = { true, generatorSource (1), Target::forSlot (5), 0.5f, false, true };                   // nested
    m.sanitise();

    CHECK (m.followers[0].attackMs == Catch::Approx (10.0f));
    CHECK (m.followers[0].releaseMs == Catch::Approx (maxFollowerReleaseMs));
    CHECK (m.followers[0].input == numInputs - 1);
    CHECK (m.generators[1].sustain == 0.0f);
    CHECK (m.generators[1].attackSlope == 1.0f);
    CHECK (m.generators[1].releaseMs == Catch::Approx (minStageMs));
    CHECK_FALSE (m.slots[0].exists);
    CHECK_FALSE (m.slots[1].exists);
    CHECK (m.slots[2].exists);
    CHECK (m.slots[2].amount == 1.0f);
    CHECK_FALSE (m.slots[3].exists);
    CHECK_FALSE (m.slots[4].exists);
    CHECK (m.slots[5].exists);
    CHECK_FALSE (m.slots[6].exists);
}

TEST_CASE ("Modulation settings: adding and removing bands keeps each connection on its band", "[sat][mod][settings][phase3]")
{
    Settings m;
    const auto ef = m.addSource (false);
    const auto eg = m.addSource (true);
    m.followers[0].input = bandInput (2);
    m.generators[0].input = bandInput (1);
    const auto onBand1 = m.connect (ef, Target::forBand (1, BandTarget::mix));
    const auto onBand2 = m.connect (eg, Target::forBand (2, BandTarget::level));
    const auto onCrossover1 = m.connect (eg, Target::forCrossover (1));
    const auto onCrossover0 = m.connect (ef, Target::forCrossover (0));
    m.slots[(size_t) onBand1].amount = 0.8f;
    m.slots[(size_t) onBand1].inverted = true;
    REQUIRE (onCrossover0 >= 0);

    SECTION ("Splitting band 1: the new band 2 copies band 1's connections, the rest move up")
    {
        m.bandInserted (1);
        CHECK (m.followers[0].input == bandInput (3));
        CHECK (m.generators[0].input == bandInput (1));
        CHECK (m.slots[(size_t) onBand1].target == Target::forBand (1, BandTarget::mix));
        CHECK (m.slots[(size_t) onBand2].target == Target::forBand (3, BandTarget::level));
        CHECK (m.slots[(size_t) onCrossover1].target == Target::forCrossover (2));
        CHECK (m.slots[(size_t) onCrossover0].target == Target::forCrossover (0));
        const auto copy = m.findSlot (ef, Target::forBand (2, BandTarget::mix));
        REQUIRE (copy >= 0);
        CHECK (m.slots[(size_t) copy].amount == Catch::Approx (0.8f));
        CHECK (m.slots[(size_t) copy].inverted);
    }

    SECTION ("Removing band 1: its connections and crossover 0 go, the rest move down")
    {
        m.bandRemoved (1);
        CHECK (m.followers[0].input == bandInput (1));
        CHECK (m.generators[0].input == bandInput (0)); // listened to the removed band: now its heir
        CHECK_FALSE (m.slots[(size_t) onBand1].exists);
        CHECK_FALSE (m.slots[(size_t) onCrossover0].exists);
        CHECK (m.slots[(size_t) onBand2].target == Target::forBand (1, BandTarget::level));
        CHECK (m.slots[(size_t) onCrossover1].target == Target::forCrossover (0));
    }

    SECTION ("Removing the first band: crossover 0 goes")
    {
        m.bandRemoved (0);
        CHECK (m.slots[(size_t) onBand1].target == Target::forBand (0, BandTarget::mix));
        CHECK_FALSE (m.slots[(size_t) onCrossover0].exists);
        CHECK (m.slots[(size_t) onCrossover1].target == Target::forCrossover (0));
    }
}

//==============================================================================
TEST_CASE ("Saturation modulation: sources with nothing connected change nothing, bit for bit", "[sat][mod][module][phase3]")
{
    const auto input = makeNoise (2, 48000, 0.7f, 11);

    for (const auto oversampling : { 0, 1, 3 })
    {
        INFO ("oversampling " << oversampling);
        const auto setUp = [] (ModRig& rig, bool neutral)
        {
            threeBands (rig.p());
            if (! neutral)
            {
                rig.band (0).driveDb = 9.0f;
                rig.band (2).toneDb = { 2.0f, 0.0f, -3.0f, 1.0f };
            }
        };

        for (const auto neutral : { true, false })
        {
            INFO ((neutral ? "neutral bands" : "bands with drive and tone"));
            ModRig plain (48000.0, 256, 2, oversampling);
            setUp (plain, neutral);
            ModRig withSources (48000.0, 256, 2, oversampling);
            setUp (withSources, neutral);
            auto& m = withSources.m();
            m.addSource (false);
            m.addSource (true);
            m.generators[0].input = bandInput (1);
            const auto off = m.connect (followerSource (0), Target::forBand (0, BandTarget::level));
            m.slots[(size_t) off].enabled = false; // switched off: as if it were not there

            const auto a = plain.run (input);
            const auto b = withSources.run (input);
            CHECK (identical (a, b));
            if (neutral)
                CHECK (identical (b, delayed (input, withSources.module.getLatencySamples())));
            // The sources do run: the interface sees them.
            CHECK (withSources.monitor.sources[0].running.load());
            CHECK (withSources.sourceOutput (followerSource (0)) > 0.5f);
            CHECK (withSources.monitor.sources[(size_t) generatorSource (0)].gateOpen.load());
            CHECK (withSources.destination (bandDestination (0, BandTarget::level)) < 0.0f); // not modulated
        }
    }
}

TEST_CASE ("Saturation modulation: a follower on the sidechain ducks a band's level", "[sat][mod][module][sidechain][phase3]")
{
    const auto rate = 48000.0;
    ModRig rig (rate, 256, 2, 1);
    auto& m = rig.m();
    const auto ef = m.addSource (false);
    m.followers[0].input = inputSidechain;
    m.followers[0].attackMs = 2.0f;
    m.followers[0].releaseMs = 50.0f;
    const auto k = m.connect (ef, Target::forBand (0, BandTarget::level));
    m.slots[(size_t) k].amount = 1.0f;
    m.slots[(size_t) k].inverted = true;

    // Music at −12 dB; the sidechain is silent for 0.5 s, then a kick at 0 dB for 0.5 s, then silent.
    const auto music = makeSine (2, (int) (1.6 * rate), 440.0, rate, 0.25f);
    const auto sidechain = steppedSine (2, 1.6, 60.0, rate, { { 0.5, 0.0f }, { 1.0, -100.0f } });
    const auto out = rig.run (music, &sidechain);

    const auto before = rmsOf (out, (int) (0.3 * rate), (int) (0.5 * rate));
    const auto ducked = rmsOf (out, (int) (0.8 * rate), (int) (1.0 * rate));
    const auto after = rmsOf (out, (int) (1.45 * rate), (int) (1.6 * rate));
    const auto reference = rmsOf (music, (int) (0.3 * rate), (int) (0.5 * rate));
    CHECK (toDb (before / reference) == Catch::Approx (0.0).margin (0.5));
    CHECK (toDb (ducked / reference) < -18.0); // level knob 0 dB (0.5) − 1 × ~1 → −24 dB
    CHECK (toDb (after / reference) == Catch::Approx (0.0).margin (0.5));
    CHECK (rig.destination (bandDestination (0, BandTarget::level)) == Catch::Approx (0.5f).margin (0.01));
    CHECK (allFinite (out));

    // No sidechain connected: it hears silence, nothing happens.
    ModRig deaf (rate, 256, 2, 1);
    deaf.parameters = rig.parameters;
    const auto quiet = deaf.run (music);
    CHECK (toDb (rmsOf (quiet, (int) (0.8 * rate), (int) (1.0 * rate)) / reference) == Catch::Approx (0.0).margin (0.5));
}

TEST_CASE ("Saturation modulation: a generator moves the drive while the input is loud", "[sat][mod][module][phase3]")
{
    const auto rate = 48000.0;
    const auto hz = 500.0;
    ModRig rig (rate, 256, 1, 1);
    auto& m = rig.m();
    const auto eg = m.addSource (true);
    auto& g = m.generators[0];
    g.thresholdDb = -24.0f;
    g.attackMs = 5.0f;
    g.decayMs = 20.0f;
    g.sustain = 1.0f;
    g.holdMs = 0.0f;
    g.releaseMs = 20.0f;
    m.slots[(size_t) m.connect (eg, Target::forBand (0, BandTarget::drive))].amount = 1.0f;

    // Quiet (below the threshold), loud, quiet again.
    const auto input = steppedSine (1, 1.5, hz, rate, { { 0.0, -36.0f }, { 0.5, -6.0f }, { 1.0, -36.0f } });
    const auto out = rig.run (input);

    const auto quiet = distortionDb (out, (int) (0.2 * rate), (int) (0.5 * rate), hz, rate);
    const auto loud = distortionDb (out, (int) (0.7 * rate), (int) (1.0 * rate), hz, rate);
    const auto quietAgain = distortionDb (out, (int) (1.2 * rate), (int) (1.5 * rate), hz, rate);
    INFO ("quiet " << quiet << " dB, loud " << loud << " dB, quiet again " << quietAgain << " dB");
    CHECK (quiet < -60.0);
    CHECK (loud > -30.0); // drive at 24 dB
    CHECK (quietAgain < -60.0);
    CHECK (allFinite (out));
}

TEST_CASE ("Saturation modulation: modulated crossovers keep 1/3 octave from their neighbours", "[sat][mod][module][crossover][phase3]")
{
    const auto rate = 48000.0;
    const auto loud = makeSine (2, (int) (0.5 * rate), 1000.0, rate, 1.0f);
    const auto third = std::pow (2.0, 1.0 / 3.0);

    SECTION ("Up: it stops 1/3 octave below the next crossover")
    {
        ModRig rig (rate);
        threeBands (rig.p());
        const auto ef = rig.m().addSource (false);
        rig.m().slots[(size_t) rig.m().connect (ef, Target::forCrossover (0))].amount = 1.0f;
        rig.run (loud);
        CHECK (unitToHz (rig.destination (crossoverDestination (0))) == Catch::Approx (2000.0 / third).epsilon (0.01));
        CHECK (rig.destination (crossoverDestination (1)) < 0.0f); // not modulated
    }

    SECTION ("Down: no lower than 20 Hz")
    {
        ModRig rig (rate);
        threeBands (rig.p());
        const auto ef = rig.m().addSource (false);
        const auto k = rig.m().connect (ef, Target::forCrossover (0));
        rig.m().slots[(size_t) k].amount = 1.0f;
        rig.m().slots[(size_t) k].inverted = true;
        rig.run (loud);
        CHECK (unitToHz (rig.destination (crossoverDestination (0))) == Catch::Approx (dsp::sat::minCrossoverHz).epsilon (0.01));
    }

    SECTION ("Two crossovers pushed towards each other do not cross nor push")
    {
        ModRig rig (rate);
        threeBands (rig.p());
        const auto ef = rig.m().addSource (false);
        const auto eg = rig.m().addSource (true);
        rig.m().generators[0].sustain = 1.0f;
        rig.m().slots[(size_t) rig.m().connect (ef, Target::forCrossover (0))].amount = 1.0f;
        const auto down = rig.m().connect (eg, Target::forCrossover (1));
        rig.m().slots[(size_t) down].amount = 1.0f;
        rig.m().slots[(size_t) down].inverted = true;
        rig.run (loud);
        const auto low = unitToHz (rig.destination (crossoverDestination (0)));
        const auto high = unitToHz (rig.destination (crossoverDestination (1)));
        INFO ("crossovers at " << low << " and " << high << " Hz");
        CHECK (high / low >= third * 0.99);
        CHECK (low <= 2000.0 / third * 1.01);   // never above its room under the other knob
        CHECK (high <= 2000.0 * 1.01);          // pushed down only, never up
    }
}

TEST_CASE ("Saturation modulation: the interface sees each destination and the slot amounts", "[sat][mod][module][phase3]")
{
    const auto rate = 48000.0;
    const auto loud = makeSine (2, (int) (0.4 * rate), 1000.0, rate, 1.0f);
    ModRig rig (rate);
    auto& m = rig.m();
    const auto ef = m.addSource (false);
    const auto eg = m.addSource (true);
    m.generators[0].sustain = 1.0f;
    m.generators[0].attackMs = 1.0f;
    const auto level = m.connect (ef, Target::forBand (0, BandTarget::level));
    m.slots[(size_t) level].amount = 0.25f;

    rig.run (loud);
    REQUIRE (rig.sourceOutput (ef) == Catch::Approx (1.0f).margin (0.01));
    CHECK (rig.destination (bandDestination (0, BandTarget::level)) == Catch::Approx (0.75f).margin (0.01));
    CHECK (rig.destination (slotDestination (level)) == Catch::Approx (0.25f));

    // The generator adds 0.5 to that slot's amount: 0.5 + 0.75 → the level knob at its top.
    const auto meta = m.connect (eg, Target::forSlot (level));
    m.slots[(size_t) meta].amount = 0.5f;
    rig.run (loud);
    REQUIRE (rig.sourceOutput (eg) == Catch::Approx (1.0f).margin (0.01));
    CHECK (rig.destination (slotDestination (level)) == Catch::Approx (0.75f).margin (0.01));
    CHECK (rig.destination (bandDestination (0, BandTarget::level)) == Catch::Approx (1.0f));

    // Inverted, it takes the amount to 0: the level is back at its knob.
    m.slots[(size_t) meta].inverted = true;
    rig.run (loud);
    CHECK (rig.destination (slotDestination (level)) == Catch::Approx (0.0f).margin (1.0e-6));
    CHECK (rig.destination (bandDestination (0, BandTarget::level)) == Catch::Approx (0.5f).margin (1.0e-6));

    // History: points at 128 per second, with the level heard and the output.
    CHECK (rig.monitor.getHistoryCount() >= (std::uint32_t) (3 * 0.4 * Monitor::historyRateHz) - 3);
    const auto last = rig.monitor.getHistoryCount() - 1;
    CHECK (rig.monitor.historyInputAt (ef, last) == Catch::Approx (1.0f).margin (0.01));
    CHECK (rig.monitor.historyOutputAt (ef, last) == Catch::Approx (1.0f).margin (0.01));
}

TEST_CASE ("Saturation modulation: a band follower hears only its band", "[sat][mod][module][phase3]")
{
    const auto rate = 48000.0;
    const auto levelHeard = [rate] (double hz)
    {
        ModRig rig (rate);
        rig.p().numBands = 2;
        rig.p().crossovers[0] = 1000.0f;
        const auto ef = rig.m().addSource (false);
        rig.m().followers[0].input = bandInput (1);
        rig.run (makeSine (2, (int) (0.5 * rate), hz, rate, 0.5f));
        return rig.sourceOutput (ef);
    };
    CHECK (levelHeard (60.0) < 0.05f);
    CHECK (levelHeard (8000.0) > 0.85f);
}

TEST_CASE ("Saturation modulation: source times do not depend on the oversampling", "[sat][mod][module][phase3]")
{
    const auto rate = 44100.0;
    std::vector<float> outputs;
    for (const auto oversampling : { 0, 1, 2, 3 })
    {
        ModRig rig (rate, 128, 2, oversampling);
        const auto ef = rig.m().addSource (false);
        rig.m().followers[0].attackMs = 40.0f;
        rig.run (steppedSine (2, 0.3, 300.0, rate, { { 0.0, -60.0f }, { 0.25, 0.0f } }));
        outputs.push_back (rig.sourceOutput (ef));
    }
    for (const auto out : outputs)
    {
        CHECK (out > 0.4f); // 50 ms of a 40 ms attack (from −60 dB): about 0.7
        CHECK (out == Catch::Approx (outputs.front()).margin (0.02));
    }
}

TEST_CASE ("Saturation modulation: \"Escuchar\" plays a source's input, over any solo", "[sat][mod][module][listen][phase3]")
{
    const auto rate = 48000.0;
    const auto input = makeNoise (2, (int) (0.6 * rate), 0.5f, 21);
    const auto sidechain = makeSine (2, (int) (0.6 * rate), 220.0, rate, 0.3f);
    const auto fade = (int) (sat::SaturationModule::listenFadeSeconds * rate) + 2;

    const auto setUp = [] (ModRig& rig)
    {
        threeBands (rig.p());
        for (int b = 0; b < 3; ++b)
            rig.band (b).driveDb = 18.0f;
        rig.p().soloMask = 1u << 1; // band 2 in solo
        rig.m().addSource (false);
        rig.m().addSource (true);
        rig.m().followers[0].input = inputSidechain;
        rig.m().generators[0].input = bandInput (0);
    };

    ModRig reference (rate);
    setUp (reference);
    const auto normal = reference.run (input, &sidechain);

    SECTION ("The sidechain, then back")
    {
        ModRig rig (rate);
        setUp (rig);
        const auto start = 20 * rig.blockSize; // on block starts: it changes between blocks
        const auto stop = 60 * rig.blockSize;
        const auto out = rig.run (input, &sidechain, [&] (int s) { rig.p().listenSource = s >= start && s < stop ? followerSource (0) : -1; });
        const auto latency = rig.module.getLatencySamples();
        CHECK (largestDifference (out, delayed (sidechain, latency), start + latency + fade, stop) < 1.0e-6f);
        CHECK (largestDifference (out, normal, 0, start) == 0.0f);
        // Listening does not touch the processing: afterwards it is the same output again.
        CHECK (largestDifference (out, normal, stop + latency + fade, out.getNumSamples()) == 0.0f);
    }

    SECTION ("The input and one band")
    {
        ModRig rig (rate);
        setUp (rig);
        rig.p().listenSource = followerSource (0);
        rig.m().followers[0].input = inputMain;
        const auto out = rig.run (input, &sidechain);
        CHECK (largestDifference (out, delayed (input, rig.module.getLatencySamples()), rig.module.getLatencySamples() + fade,
                                  out.getNumSamples())
               < 1.0e-6f);

        // Band 1 before its processing: the same as hearing it in solo with no drive.
        ModRig bandRig (rate);
        setUp (bandRig);
        bandRig.p().listenSource = generatorSource (0);
        ModRig soloRig (rate);
        threeBands (soloRig.p());
        soloRig.p().soloMask = 1u;
        const auto heard = bandRig.run (input, &sidechain);
        const auto solo = soloRig.run (input);
        CHECK (largestDifference (heard, solo, (int) (0.1 * rate), heard.getNumSamples()) < 1.0e-5f);
    }

    SECTION ("A source that does not exist is not heard")
    {
        ModRig rig (rate);
        setUp (rig);
        rig.p().listenSource = generatorSource (3);
        CHECK (largestDifference (rig.run (input, &sidechain), normal, 0, input.getNumSamples()) == 0.0f);
    }
}

TEST_CASE ("Saturation modulation: when the last connection goes, back to bit for bit", "[sat][mod][module][phase3]")
{
    const auto rate = 48000.0;
    ModRig rig (rate, 256, 2, 1);
    threeBands (rig.p());
    const auto ef = rig.m().addSource (false);
    rig.m().slots[(size_t) rig.m().connect (ef, Target::forBand (1, BandTarget::drive))].amount = 0.6f;
    rig.m().slots[(size_t) rig.m().connect (ef, Target::forCrossover (1))].amount = 0.2f;
    rig.m().slots[(size_t) rig.m().connect (ef, Target::forBand (2, BandTarget::high))].amount = 0.7f;

    const auto input = makeNoise (2, (int) (1.0 * rate), 0.6f, 31);
    const auto cut = (int) (0.4 * rate);
    const auto out = rig.run (input, nullptr, [&] (int start)
    {
        if (start >= cut)
            rig.m().slots = {}; // disconnected; the follower stays
    });
    const auto dry = delayed (input, rig.module.getLatencySamples());
    CHECK_FALSE (identical (out, dry));
    // Back at rest, the module is on standby (the follower runs): the input, untouched.
    CHECK (identical (out, dry, (int) (0.7 * rate)));
    CHECK (rig.monitor.sources[0].running.load());
    // No click on the way: no step larger than while it was modulated.
    CHECK (maxStep (out, cut, (int) (0.7 * rate)) <= maxStep (out, (int) (0.1 * rate), cut) * 1.05f);
}

TEST_CASE ("Saturation modulation: restarts keep the sources, a reset starts them again", "[sat][mod][module][phase3]")
{
    const auto rate = 48000.0;
    ModRig rig (rate, 256, 2, 0);
    const auto eg = rig.m().addSource (true);
    rig.m().generators[0].sustain = 0.6f;
    rig.m().generators[0].holdMs = 5000.0f;
    rig.m().connect (eg, Target::forBand (0, BandTarget::drive));
    const auto loud = makeSine (2, (int) (0.3 * rate), 300.0, rate, 0.5f);
    rig.run (loud);
    REQUIRE (rig.monitor.sources[(size_t) eg].stage.load() == (int) dsp::mod::EnvelopeGenerator::Stage::sustain);

    // More bands, a new slope, another oversampling: the generator goes on.
    rig.p().numBands = 3;
    rig.p().slopeIndices[0] = 3;
    rig.p().oversamplingIndex = 2;
    const auto silence = makeSine (2, (int) (0.2 * rate), 300.0, rate, 0.0f);
    rig.run (silence);
    CHECK (rig.monitor.sources[(size_t) eg].stage.load() == (int) dsp::mod::EnvelopeGenerator::Stage::hold);
    CHECK (rig.sourceOutput (eg) == Catch::Approx (0.6f).margin (0.01));

    // A reset (the host stops, or the module is switched on again): from rest.
    rig.module.reset();
    rig.run (makeSine (2, 256, 300.0, rate, 0.0f));
    CHECK (rig.monitor.sources[(size_t) eg].stage.load() == (int) dsp::mod::EnvelopeGenerator::Stage::idle);
    CHECK (rig.sourceOutput (eg) == 0.0f);
}

TEST_CASE ("Saturation modulation: everything modulated at full range stays finite and bounded", "[sat][mod][module][phase3]")
{
    for (const auto oversampling : { 0, 1, 3 })
    {
        INFO ("oversampling " << oversampling);
        ModRig rig (44100.0, 333, 2, oversampling);
        rig.p().numBands = 6;
        for (int j = 0; j < 5; ++j)
            rig.p().crossovers[(size_t) j] = (float) (80.0 * std::pow (2.5, j));
        for (int b = 0; b < 6; ++b)
        {
            rig.band (b).style = (dsp::sat::Style) ((b * 5) % dsp::sat::numStyles);
            rig.band (b).driveDb = 12.0f;
            rig.band (b).feedback = 0.7f;
        }
        rig.m() = fullModulation (6, true);
        juce::Random random (3);
        for (auto& slot : rig.m().slots)
        {
            slot.amount = 1.0f;
            slot.inverted = random.nextBool();
        }
        const auto input = makeNoise (2, 44100, 1.0f, 41);
        const auto sidechain = makeNoise (2, 44100, 0.9f, 42);
        const auto out = rig.run (input, &sidechain);
        CHECK (allFinite (out));
        CHECK (peakOf (out) < 64.0f);
    }
}

TEST_CASE ("Saturation modulation: processing does not allocate", "[sat][mod][module][realtime][phase3]")
{
    ModRig rig (48000.0, 512, 2, 1);
    const auto input = makeNoise (2, 512, 0.5f, 3);
    const auto sidechain = makeNoise (2, 512, 0.5f, 4);
    juce::AudioBuffer<float> buffer (2, 512);
    const auto sc = juce::dsp::AudioBlock<const float> (sidechain);

    rig.m() = fullModulation (6, true);
    buffer.makeCopyOf (input);
    rig.module.setParameters (rig.parameters);
    rig.module.process (juce::dsp::AudioBlock<float> (buffer), &sc);

    ScopedAllocationCounter counter;
    for (int round = 0; round < 60; ++round)
    {
        rig.p().numBands = 1 + round % 6;
        rig.p().oversamplingIndex = round % 4;
        rig.p().soloMask = round % 7 == 0 ? 2u : 0u;
        rig.p().listenSource = round % 5 == 0 ? round % maxSources : -1;
        rig.m() = fullModulation (rig.p().numBands, round % 2 == 0);
        if (round % 9 == 0)
            rig.m().slots = {};
        for (int b = 0; b < sat::maxBands; ++b)
            rig.band (b).driveDb = (float) ((round * 5 + b) % 25);
        buffer.makeCopyOf (input, true);
        rig.module.setParameters (rig.parameters);
        rig.module.process (juce::dsp::AudioBlock<float> (buffer), round % 3 == 0 ? nullptr : &sc);
    }
    CHECK (counter.getCount() == 0);
}
