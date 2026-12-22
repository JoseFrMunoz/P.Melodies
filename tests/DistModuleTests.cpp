// SPDX-License-Identifier: AGPL-3.0-or-later
// Copyright (C) 2026 JoseFrMunoz
// This file is part of P.Melodies. See LICENSE for the full license text.
//
// Phase 4 tests of the distortion module (§7, §9, §12 «Distorsión: respuestas de P.P.»): mix 0 %
// identical to the input, the defaults untouched below 0 dBFS, each mode following its curve,
// Bitcrusher at 16 bits nearly transparent, Downsample at the chosen rate, no NaN/Inf, DC
// removed, pre filters, tone, output after the mix, aliasing, no clicks, standby, the waveform
// feed and real-time safety.

#include "AllocationTracker.h"
#include "Measurement.h"
#include "TestHelpers.h"

#include "core/AudioEngine.h"
#include "modules/dist/DistortionModule.h"

#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>

using namespace pm;
using namespace pmtest;
using dsp::dist::Mode;

namespace
{
/** A DistortionModule on its own, processed in blocks like the chain does. */
struct DistRig
{
    explicit DistRig (double rate = 48000.0, int block = 256, int channels = 2, int minimumOversampling = 0)
        : sampleRate (rate), blockSize (block)
    {
        module.setMinimumOversamplingIndex (minimumOversampling);
        module.prepare ({ rate, (juce::uint32) block, (juce::uint32) channels });
    }

    dist::Parameters& p() noexcept { return parameters.dist; }

    juce::AudioBuffer<float> run (const juce::AudioBuffer<float>& input, const std::function<void (int startSample)>& beforeBlock = {})
    {
        juce::AudioBuffer<float> output (input);
        for (int start = 0; start < output.getNumSamples(); start += blockSize)
        {
            const auto n = juce::jmin (blockSize, output.getNumSamples() - start);
            if (beforeBlock)
                beforeBlock (start);
            module.setParameters (parameters);
            auto block = juce::dsp::AudioBlock<float> (output).getSubBlock ((size_t) start, (size_t) n);
            module.process (block, nullptr);
        }
        return output;
    }

    int latency() const noexcept { return module.getLatencySamples(); }

    dist::DistortionModule module;
    ModuleParameters parameters;
    double sampleRate;
    int blockSize;
};

/** Number of samples that differ from the input delayed by `latency`. */
int mismatches (const juce::AudioBuffer<float>& input, const juce::AudioBuffer<float>& output, int latency, int from = 0)
{
    int count = 0;
    for (int ch = 0; ch < input.getNumChannels(); ++ch)
        for (int i = juce::jmax (from, latency); i < input.getNumSamples(); ++i)
            if (output.getSample (ch, i) != input.getSample (ch, i - latency))
                ++count;
    return count;
}

double meanOf (const juce::AudioBuffer<float>& b, int start, int end, int ch = 0)
{
    double sum = 0.0;
    for (int i = start; i < end; ++i)
        sum += b.getSample (ch, i);
    return sum / (end - start);
}

/** Gain in dB of a module setting for a sine, measured by fitting the sine at its frequency. */
double sineGainDb (DistRig& rig, double hz, float amplitude = 0.25f)
{
    const auto fs = rig.sampleRate;
    const auto n = (int) fs;
    const auto input = makeSine (1, n, hz, fs, amplitude);
    const auto out = rig.run (input);
    const auto fit = measure::fitSine (out.getReadPointer (0), n / 2, n, hz, fs);
    return measure::toDb (fit.amplitude / amplitude);
}
} // namespace

TEST_CASE ("Distortion module: mix 0 % is identical to the input, bit for bit", "[dist][module][phase4]")
{
    for (int m = 0; m < dsp::dist::numModes; ++m)
        for (const auto oversampling : { 0, 1, 3 })
        {
            INFO ("mode " << m << ", oversampling " << oversampling);
            DistRig rig (48000.0, 256, 2, 0);
            rig.p().mode = (Mode) m;
            rig.p().driveDb = 30.0f;
            rig.p().toneDb = 6.0f;
            rig.p().preHighPassHz = 300.0f;
            rig.p().preLowPassHz = 5000.0f;
            rig.p().oversamplingIndex = oversampling;
            rig.p().mix = 0.0f;
            const auto input = makeNoise (2, 20000, 0.9f, 4);
            const auto out = rig.run (input);
            CHECK (mismatches (input, out, rig.latency()) == 0);
        }
}

TEST_CASE ("Distortion module: the defaults leave a signal below 0 dBFS untouched, bit for bit, at any quality",
           "[dist][module][phase4]")
{
    for (const auto quality : { 0, 1, 2, 4 })
    {
        INFO ("global quality index " << quality);
        DistRig rig (48000.0, 512, 2, quality);
        // −8 dBFS noise: even its peaks between samples stay below 0 dBFS at the oversampled rates.
        const auto input = makeNoise (2, 48000, 0.4f, 5);
        const auto out = rig.run (input);
        CHECK (mismatches (input, out, rig.latency()) == 0);
    }
}

TEST_CASE ("Distortion module: the defaults go on standby again after cutting a peak", "[dist][module][standby][phase4]")
{
    constexpr double fs = 48000.0;
    DistRig rig (fs, 480, 1, 1); // 2x from the global quality
    auto input = makeSine (1, (int) fs, 440.0, fs, 0.5f);
    for (int i = 12000; i < 12480; ++i)
        input.setSample (0, i, input.getSample (0, i) * 3.0f); // a burst at +3.5 dBFS
    const auto out = rig.run (input);
    const auto latency = rig.latency();

    // Before the burst: bit-exact. During it: cut at 0 dBFS (a little overshoot from the 2x filters).
    CHECK (mismatches (input, out, latency, 0) > 0);
    int before = 0;
    for (int i = latency; i < 11000; ++i)
        before += out.getSample (0, i) != input.getSample (0, i - latency) ? 1 : 0;
    CHECK (before == 0);
    CHECK (peakOf (out, 12000 + latency, 12480 + latency) < 1.1f);
    CHECK (peakOf (out, 12000 + latency, 12480 + latency) > 0.95f);

    // Some time after it: bit-exact again.
    int after = 0;
    for (int i = 36000; i < (int) fs; ++i)
        after += out.getSample (0, i) != input.getSample (0, i - latency) ? 1 : 0;
    CHECK (after == 0);
}

TEST_CASE ("Distortion module: each mode follows its transfer curve", "[dist][module][phase4]")
{
    // Without oversampling, filters or tone, the output is the curve of the driven input (held,
    // for Downsample), with the residual's DC removed: p + blocker (curve − p). The same maths
    // runs here, sample by sample, and must give the module's output.
    constexpr double fs = 48000.0;
    const auto n = (int) fs;
    const auto input = makeSine (1, n, 200.0, fs, 0.8f);
    const auto pole = (float) std::exp (-juce::MathConstants<double>::twoPi * dist::DistortionModule::dcBlockHz / fs);

    for (int m = 0; m < dsp::dist::numModes; ++m)
    {
        INFO ("mode " << m);
        DistRig rig (fs, 256, 1, 0);
        rig.p().mode = (Mode) m;
        rig.p().driveDb = 12.0f;
        rig.p().bits = 5.0f;
        rig.p().rateHz = 4000.0f;
        const auto out = rig.run (input);
        const auto gain = juce::Decibels::decibelsToGain (12.0f);
        const auto step = dsp::dist::bitStep (5.0f);
        const auto latency = rig.latency();

        dsp::dist::SampleHold hold;
        hold.reset();
        auto z = 0.0f;
        auto worst = 0.0;
        for (int i = 0; i + latency < n; ++i)
        {
            const auto p = input.getSample (0, i);
            auto y = dsp::dist::shape ((Mode) m, p * gain, step);
            if ((Mode) m == Mode::downsample)
                y = hold.process (y, 4000.0 / fs);
            const auto residual = y - p;
            const auto blocked = residual - z;
            z = residual - pole * blocked;
            if (i > n / 2)
                worst = juce::jmax (worst, std::abs ((double) out.getSample (0, i + latency) - (p + blocked)));
        }
        CHECK (worst < 1.0e-5);
    }
}

TEST_CASE ("Distortion module: Bitcrusher at 16 bits is nearly transparent", "[dist][module][phase4]")
{
    DistRig rig (48000.0, 256, 2, 0);
    rig.p().mode = Mode::bitcrusher;
    rig.p().bits = 16.0f;
    const auto input = makeNoise (2, 48000, 0.5f, 6);
    const auto out = rig.run (input);
    auto worst = 0.0f;
    for (int ch = 0; ch < 2; ++ch)
        for (int i = 24000; i < 48000; ++i)
            worst = juce::jmax (worst, std::abs (out.getSample (ch, i) - input.getSample (ch, i - rig.latency())));
    CHECK (measure::toDb (worst) < -90.0);

    // And 4 bits is not.
    DistRig crushed (48000.0, 256, 2, 0);
    crushed.p().mode = Mode::bitcrusher;
    crushed.p().bits = 4.0f;
    const auto rough = crushed.run (input);
    worst = 0.0f;
    for (int i = 24000; i < 48000; ++i)
        worst = juce::jmax (worst, std::abs (rough.getSample (0, i) - input.getSample (0, i - crushed.latency())));
    CHECK (measure::toDb (worst) > -30.0);
}

TEST_CASE ("Distortion module: Downsample holds samples at the chosen rate", "[dist][module][phase4]")
{
    SECTION ("Without oversampling the output is made of steps at that rate")
    {
        for (const auto fs : { 44100.0, 48000.0, 96000.0 })
            for (const auto rate : { 100.0f, 1000.0f, 11000.0f, 30000.0f })
            {
                INFO ("rate " << fs << ", downsample to " << rate << " Hz");
                DistRig rig (fs, 512, 1, 0);
                rig.p().mode = Mode::downsample;
                rig.p().rateHz = rate;
                const auto input = makeNoise (1, (int) fs * 2, 0.5f, 7);
                const auto out = rig.run (input);
                // One jump per held sample. Within a step the output only moves by what the DC
                // blocker lets through of the lowest frequencies (well under 5e-3 here).
                int changes = 0;
                for (int i = (int) fs + 1; i < 2 * (int) fs; ++i)
                    changes += std::abs (out.getSample (0, i) - out.getSample (0, i - 1)) > 5.0e-3f ? 1 : 0;
                CHECK (changes == Catch::Approx (rate).epsilon (0.03));
            }
    }

    SECTION ("Its images below Nyquist are the same with or without oversampling (answer 8)")
    {
        // A sine at 15 % of the hold rate R gets an image at R − f, sinc-weighted: about −15 dB.
        constexpr double fs = 48000.0;
        for (const auto rate : { 1000.0, 4000.0, 11000.0 })
            for (const auto oversampling : { 0, 2 })
            {
                INFO ("downsample to " << rate << " Hz, oversampling " << oversampling);
                DistRig rig (fs, 512, 1, 0);
                rig.p().mode = Mode::downsample;
                rig.p().rateHz = (float) rate;
                rig.p().oversamplingIndex = oversampling;
                const auto f = 0.15 * rate;
                const auto input = makeSine (1, (int) fs * 2, f, fs, 0.5f);
                const auto out = rig.run (input);
                const auto fundamental = measure::fitSine (out.getReadPointer (0), (int) fs, 2 * (int) fs, f, fs).amplitude;
                const auto image = measure::fitSine (out.getReadPointer (0), (int) fs, 2 * (int) fs, rate - f, fs).amplitude;
                const auto expectedDb = measure::toDb ((std::sin (0.85 * juce::MathConstants<double>::pi) / 0.85)
                                                       / (std::sin (0.15 * juce::MathConstants<double>::pi) / 0.15));
                CHECK (measure::toDb (image / fundamental) == Catch::Approx (expectedDb).margin (1.0));
            }
    }

    SECTION ("At or above the project rate it changes nothing")
    {
        DistRig rig (44100.0, 512, 1, 0);
        rig.p().mode = Mode::downsample;
        rig.p().rateHz = 48000.0f;
        const auto input = makeNoise (1, 20000, 0.5f, 8);
        const auto out = rig.run (input);
        CHECK (mismatches (input, out, rig.latency(), 10000) == 0);
    }
}

TEST_CASE ("Distortion module: no NaN or Inf in any mode, at any setting", "[dist][module][phase4]")
{
    for (const auto rate : allSampleRates)
        for (int m = 0; m < dsp::dist::numModes; ++m)
        {
            INFO ("rate " << rate << ", mode " << m);
            DistRig rig (rate, 333, 2, 1);
            rig.p().mode = (Mode) m;
            rig.p().driveDb = 48.0f;
            rig.p().toneDb = 12.0f;
            rig.p().outputDb = 24.0f;
            rig.p().preHighPassHz = 2000.0f;
            rig.p().preLowPassHz = 1000.0f;
            rig.p().bits = 1.0f;
            rig.p().rateHz = 100.0f;
            rig.p().oversamplingIndex = 3;
            auto input = makeNoise (2, 12000, 4.0f, 9);
            for (int i = 6000; i < 12000; ++i)
                for (int ch = 0; ch < 2; ++ch)
                    input.setSample (ch, i, i < 9000 ? 0.0f : 1.0e-30f);
            const auto out = rig.run (input);
            CHECK (allFinite (out));
            CHECK (peakOf (out) < 1000.0f);
        }
}

TEST_CASE ("Distortion module: peaks stay at 0 dBFS before the tone and output, and the DC is removed",
           "[dist][module][phase4]")
{
    constexpr double fs = 48000.0;
    const auto input = makeSine (1, (int) fs, 110.0, fs, 0.7f);
    for (int m = 0; m < dsp::dist::numModes; ++m)
        for (const auto drive : { 0.0f, 24.0f, 48.0f })
        {
            INFO ("mode " << m << ", drive " << drive);
            DistRig rig (fs, 256, 1, 0);
            rig.p().mode = (Mode) m;
            rig.p().driveDb = drive;
            rig.p().bits = 3.0f;
            const auto out = rig.run (input);
            // The DC blocker may add a little on heavily clipped lows (docs/dsp/distorsion.md).
            CHECK (peakOf (out, 24000, 48000) <= 1.06f);
            CHECK (std::abs (meanOf (out, 24000, 48000)) < 2.0e-3);
        }
}

TEST_CASE ("Distortion module: pre filters shape only what is distorted", "[dist][module][phase4]")
{
    SECTION ("Pre HP removes the lows")
    {
        DistRig rig (48000.0, 256, 1, 0);
        rig.p().preHighPassHz = 2000.0f;
        CHECK (sineGainDb (rig, 100.0) < -45.0);
    }
    SECTION ("Pre LP removes the highs")
    {
        DistRig rig (48000.0, 256, 1, 0);
        rig.p().preLowPassHz = 1000.0f;
        CHECK (sineGainDb (rig, 10000.0) < -35.0);
    }
    SECTION ("At the ends of their ranges they do nothing")
    {
        DistRig rig (48000.0, 256, 1, 0);
        rig.p().preHighPassHz = dsp::dist::minPreHighPassHz;
        rig.p().preLowPassHz = dsp::dist::maxPreLowPassHz;
        const auto input = makeNoise (1, 20000, 0.5f, 10);
        CHECK (mismatches (input, rig.run (input), rig.latency()) == 0);
    }
    SECTION ("Half mix keeps the dry part complete")
    {
        DistRig rig (48000.0, 256, 1, 0);
        rig.p().preHighPassHz = 2000.0f;
        rig.p().mix = 0.5f;
        CHECK (sineGainDb (rig, 100.0) == Catch::Approx (-6.02).margin (0.1));
    }
}

TEST_CASE ("Distortion module: tone tilts around 1 kHz like the EQ's tilt", "[dist][module][phase4]")
{
    for (const auto tone : { 6.0f, -6.0f, 12.0f })
    {
        INFO ("tone " << tone);
        DistRig low (48000.0, 256, 1, 0), mid (48000.0, 256, 1, 0), high (48000.0, 256, 1, 0);
        for (auto* rig : { &low, &mid, &high })
            rig->p().toneDb = tone;
        CHECK (sineGainDb (mid, 1000.0) == Catch::Approx (0.0).margin (0.5));
        CHECK (sineGainDb (low, 40.0) == Catch::Approx (-tone).margin (0.5));
        CHECK (sineGainDb (high, 18000.0) == Catch::Approx (tone).margin (0.6));
    }
}

TEST_CASE ("Distortion module: output comes after the mix", "[dist][module][phase4]")
{
    DistRig rig (48000.0, 256, 1, 0);
    rig.p().mix = 0.0f;
    rig.p().outputDb = -6.0f;
    CHECK (sineGainDb (rig, 1000.0) == Catch::Approx (-6.0).margin (0.05));
}

TEST_CASE ("Distortion module: the drive is not compensated", "[dist][module][phase4]")
{
    // Answer 2: a quiet sine through Hard clip gets louder with the drive, up to 0 dBFS.
    DistRig quiet (48000.0, 256, 1, 0), driven (48000.0, 256, 1, 0);
    driven.p().driveDb = 12.0f;
    const auto input = makeSine (1, 48000, 300.0, 48000.0, 0.05f);
    CHECK (rmsOf (driven.run (input), 24000, 48000) / rmsOf (quiet.run (input), 24000, 48000)
           == Catch::Approx (juce::Decibels::decibelsToGain (12.0)).epsilon (0.01));
}

TEST_CASE ("Distortion module: oversampling reduces the aliasing", "[dist][module][aliasing][phase4]")
{
    constexpr double fs = 48000.0;
    constexpr int fftSize = 1 << 15;
    constexpr int bin = 2931;
    const auto hz = measure::binFrequency (bin, fftSize, fs);

    const auto aliasingDb = [&] (Mode mode, int oversampling)
    {
        DistRig rig (fs, 512, 1, 0);
        rig.p().mode = mode;
        rig.p().driveDb = 18.0f;
        rig.p().oversamplingIndex = oversampling;
        const auto settle = 8192;
        const auto input = makeSine (1, settle + fftSize, hz, fs, 0.5f);
        const auto output = rig.run (input);
        return measure::analyseHarmonics (output.getReadPointer (0) + settle, fftSize, bin).otherDb();
    };

    for (const auto mode : { Mode::hardClip, Mode::foldback, Mode::rectifier, Mode::fuzz })
    {
        const auto plain = aliasingDb (mode, 0);
        const auto oversampled = aliasingDb (mode, 3);
        INFO ("mode " << (int) mode << ": " << plain << " dB without oversampling, " << oversampled << " dB at 8x");
        CHECK (oversampled < plain - 15.0);
    }
}

TEST_CASE ("Distortion module: changes while playing do not click", "[dist][module][clicks][phase4]")
{
    constexpr double fs = 48000.0;
    const auto n = (int) (1.5 * fs);
    const auto input = makeSine (2, n, 150.0, fs, 0.25f);

    const auto score = [&] (const std::function<void (DistRig&, int)>& change)
    {
        DistRig rig (fs, 256, 2, 1);
        rig.p().mode = Mode::fuzz;
        rig.p().mix = 0.5f;
        const auto out = rig.run (input, [&] (int start) { change (rig, start); });
        return measure::clickScore (out.getReadPointer (0), out.getNumSamples(), fs, (int) (0.2 * fs));
    };

    const auto reference = score ([] (DistRig&, int) {});
    INFO ("reference " << reference);

    SECTION ("Mode")
    {
        // Between the smooth modes (the others make steps by design).
        const auto s = score ([] (DistRig& rig, int start)
                              { rig.p().mode = (start / 6000) % 2 == 0 ? Mode::fuzz : Mode::rectifier; });
        CHECK (s < reference + 3.0e-3);
    }
    SECTION ("Drive, mix, output and tone")
    {
        const auto s = score ([] (DistRig& rig, int start)
                              {
                                  const auto step = start / 6000;
                                  rig.p().driveDb = (float) (step % 3) * 6.0f;
                                  rig.p().mix = step % 4 == 0 ? 1.0f : 0.5f;
                                  rig.p().outputDb = step % 5 == 0 ? -6.0f : 0.0f;
                                  rig.p().toneDb = step % 2 == 0 ? 0.0f : 6.0f; // on and off
                              });
        CHECK (s < reference + 3.0e-3);
    }
    SECTION ("Pre filters switching on and off")
    {
        const auto s = score ([] (DistRig& rig, int start)
                              {
                                  const auto step = start / 6000;
                                  rig.p().preHighPassHz = step % 2 == 0 ? dsp::dist::minPreHighPassHz : 80.0f;
                                  rig.p().preLowPassHz = step % 3 == 0 ? dsp::dist::maxPreLowPassHz : 6000.0f;
                              });
        CHECK (s < reference + 3.0e-3);
    }
}

TEST_CASE ("Distortion module: the waveform display gets the input and output of the heard module", "[dist][module][phase4]")
{
    auto p = EngineParameters();
    p.realtimeOversamplingIndex = 0;
    for (auto id : { ModuleId::eq, ModuleId::compressor, ModuleId::saturation })
        p.moduleEnabled[(size_t) id] = false;
    p.clipperEnabled = false;
    p.modules.dist.driveDb = 24.0f;
    auto engine = std::make_unique<AudioEngine> (createModule);
    engine->prepare (48000.0, 512, 1, p);
    auto& frames = engine->getDistortionScope().getFrames();
    frames.reset();

    const auto input = makeSine (1, 4800, 200.0, 48000.0, 0.5f);
    runEngine (*engine, input, blockSizes (4800, 512), p);

    std::vector<dsp::dist::ScopeFrame> got ((size_t) frames.getNumReady());
    frames.pop (got.data(), (int) got.size());
    REQUIRE (got.size() >= 4000);
    auto inPeak = 0.0f, outPeak = 0.0f;
    for (const auto& f : got)
    {
        inPeak = juce::jmax (inPeak, std::abs (f.input));
        outPeak = juce::jmax (outPeak, std::abs (f.output));
    }
    CHECK (inPeak == Catch::Approx (0.5f).margin (0.01));
    CHECK (outPeak == Catch::Approx (1.0f).margin (0.1)); // +24 dB into Hard clip
}

TEST_CASE ("Distortion module: processing does not allocate", "[dist][module][realtime][phase4]")
{
    DistRig rig (48000.0, 512, 2, 1);
    const auto input = makeNoise (2, 512, 0.5f, 11);
    juce::AudioBuffer<float> buffer (2, 512);

    rig.p().driveDb = 6.0f;
    buffer.makeCopyOf (input);
    rig.module.setParameters (rig.parameters);
    rig.module.process (juce::dsp::AudioBlock<float> (buffer), nullptr);

    ScopedAllocationCounter counter;
    for (int round = 0; round < 60; ++round)
    {
        rig.p().mode = (Mode) (round % dsp::dist::numModes);
        rig.p().oversamplingIndex = round % 4;
        rig.p().driveDb = (float) (round % 7) * 6.0f;
        rig.p().toneDb = (float) (round % 3 - 1) * 6.0f;
        rig.p().preHighPassHz = round % 2 == 0 ? 20.0f : 300.0f;
        rig.p().preLowPassHz = round % 3 == 0 ? 20000.0f : 4000.0f;
        rig.p().mix = (float) (round % 5) / 4.0f;
        rig.p().outputDb = (float) (round % 3) - 1.0f;
        rig.p().bits = 1.0f + (float) (round % 16);
        rig.p().rateHz = 100.0f * (float) (1 + round % 50);
        buffer.makeCopyOf (input, true);
        rig.module.setParameters (rig.parameters);
        rig.module.process (juce::dsp::AudioBlock<float> (buffer), nullptr);
    }
    CHECK (counter.getCount() == 0);
}
