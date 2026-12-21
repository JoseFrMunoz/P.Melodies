// SPDX-License-Identifier: AGPL-3.0-or-later
// Copyright (C) 2026 JoseFrMunoz
// This file is part of P.Melodies. See LICENSE for the full license text.
//
// Phase 3 tests of the modulation sources (§12 «Saturación: modulación»): the envelope
// follower (level scale, attack and release times, transient mode, mode switch) and the
// envelope generator (stages and their times, slopes, gate hysteresis, retrigger without jumps,
// neutral sustain, sustain glide, low notes), at every sample rate.

#include "TestHelpers.h"

#include "dsp/mod/EnvelopeFollower.h"
#include "dsp/mod/EnvelopeGenerator.h"

#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>

using namespace pm;
using namespace pmtest;
using dsp::mod::EnvelopeFollower;
using dsp::mod::EnvelopeGenerator;
using Stage = EnvelopeGenerator::Stage;

namespace
{
float amplitudeOf (float db) { return std::pow (10.0f, db / 20.0f); }

int samples (double ms, double rate) { return (int) std::lround (ms * 0.001 * rate); }

/** Feeds a constant peak for `ms` and returns the last output. */
template <typename Source>
float hold (Source& source, float peak, double ms, double rate)
{
    auto out = source.getOutput();
    for (int i = 0; i < samples (ms, rate); ++i)
        out = source.process (peak);
    return out;
}

EnvelopeFollower follower (double rate, float attackMs, float releaseMs, bool transient = false)
{
    EnvelopeFollower f;
    f.prepare (rate);
    f.setSettings ({ attackMs, releaseMs, transient });
    return f;
}

EnvelopeGenerator generator (double rate, const EnvelopeGenerator::Settings& settings)
{
    EnvelopeGenerator g;
    g.prepare (rate);
    g.setSettings (settings);
    return g;
}

/** Stages of the generator test: −24 dB threshold, 10 ms delay, 20 ms attack, 50 ms decay to 0.5, 30 ms hold, 100 ms release. */
EnvelopeGenerator::Settings stagesSettings()
{
    EnvelopeGenerator::Settings s;
    s.thresholdDb = -24.0f;
    s.delayMs = 10.0f;
    s.attackMs = 20.0f;
    s.decayMs = 50.0f;
    s.sustain = 0.5f;
    s.holdMs = 30.0f;
    s.releaseMs = 100.0f;
    return s;
}
} // namespace

//==============================================================================
TEST_CASE ("Envelope follower: −60 dB gives 0, 0 dB gives 1, in a straight line in dB", "[mod][dsp][follower][phase3]")
{
    CHECK (dsp::mod::unitFromDb (-80.0f) == 0.0f);
    CHECK (dsp::mod::unitFromDb (-60.0f) == 0.0f);
    CHECK (dsp::mod::unitFromDb (-30.0f) == Catch::Approx (0.5f));
    CHECK (dsp::mod::unitFromDb (0.0f) == 1.0f);
    CHECK (dsp::mod::unitFromDb (6.0f) == 1.0f);
    CHECK (dsp::mod::toDb (0.0f) == dsp::mod::floorDb);

    for (const auto rate : allSampleRates)
    {
        INFO ("rate " << rate);
        for (const auto db : { -70.0f, -48.0f, -24.0f, -12.0f, -3.0f, 0.0f, 6.0f })
        {
            INFO ("level " << db << " dB");
            // A real sine: the 5 ms peak hold makes it a steady level.
            auto f = follower (rate, 1.0f, 5.0f);
            const auto sine = makeSine (1, samples (300.0, rate), 220.0, rate, amplitudeOf (db));
            float out = 0.0f;
            float lowest = 2.0f;
            for (int i = 0; i < sine.getNumSamples(); ++i)
            {
                out = f.process (std::abs (sine.getSample (0, i)));
                if (i > samples (200.0, rate))
                    lowest = std::min (lowest, out);
            }
            const auto expected = dsp::mod::unitFromDb (db);
            CHECK (out == Catch::Approx (expected).margin (0.01));
            CHECK (out - lowest < 0.01f); // steady, not following each half wave
        }
    }
}

TEST_CASE ("Envelope follower: attack and release times, at every sample rate", "[mod][dsp][follower][phase3]")
{
    for (const auto rate : allSampleRates)
    {
        INFO ("rate " << rate);
        for (const auto& times : { std::pair { 10.0f, 150.0f }, std::pair { 1.0f, 40.0f }, std::pair { 200.0f, 2000.0f } })
        {
            const auto [attack, release] = times;
            INFO ("attack " << attack << " ms, release " << release << " ms");
            auto f = follower (rate, attack, release);
            hold (f, amplitudeOf (-60.0f), 5.0 * release + 50.0, rate);
            REQUIRE (f.getOutput() == Catch::Approx (0.0f).margin (1.0e-4));

            // Going up: 63 % of the step (in dB) in the attack time.
            CHECK (hold (f, 1.0f, attack, rate) == Catch::Approx (1.0f - std::exp (-1.0f)).margin (0.01));
            hold (f, 1.0f, 10.0 * attack + 20.0, rate);
            REQUIRE (f.getOutput() == Catch::Approx (1.0f).margin (1.0e-3));

            // Going down: after the 5 ms peak hold, 63 % of the way down in the release time.
            CHECK (hold (f, amplitudeOf (-60.0f), EnvelopeFollower::peakWindowMs, rate) == Catch::Approx (1.0f).margin (1.0e-3));
            CHECK (hold (f, amplitudeOf (-60.0f), release, rate) == Catch::Approx (std::exp (-1.0f)).margin (0.01));
        }
    }
}

TEST_CASE ("Envelope follower: transient mode answers hits, not steady sound", "[mod][dsp][follower][phase3]")
{
    for (const auto rate : { 44100.0, 48000.0, 192000.0 })
    {
        INFO ("rate " << rate);
        auto f = follower (rate, 0.5f, 60.0f, true);

        // A hit from silence: a clear peak, then back to 0 while the sound stays.
        float peak = 0.0f;
        for (int i = 0; i < samples (60.0, rate); ++i)
            peak = std::max (peak, f.process (amplitudeOf (-6.0f)));
        CHECK (peak > 0.4f);
        CHECK (hold (f, amplitudeOf (-6.0f), 1000.0, rate) < 0.02f);

        // A steady sound from the start (after settling) gives nothing.
        auto steady = follower (rate, 0.5f, 60.0f, true);
        hold (steady, amplitudeOf (-12.0f), 2000.0, rate);
        CHECK (steady.getOutput() < 0.01f);

        // Louder hits give higher peaks.
        const auto hitPeak = [rate] (float db)
        {
            auto g = follower (rate, 0.5f, 60.0f, true);
            hold (g, amplitudeOf (-60.0f), 200.0, rate);
            float p = 0.0f;
            for (int i = 0; i < samples (60.0, rate); ++i)
                p = std::max (p, g.process (amplitudeOf (db)));
            return p;
        };
        CHECK (hitPeak (-30.0f) < hitPeak (-12.0f));
        CHECK (hitPeak (-12.0f) < hitPeak (0.0f));
    }
}

TEST_CASE ("Envelope follower: switching the mode continues from where the other mode is", "[mod][dsp][follower][phase3]")
{
    const auto rate = 48000.0;
    const auto input = makeNoise (1, samples (800.0, rate), 0.7f, 5);
    auto switched = follower (rate, 5.0f, 80.0f, false);
    auto always = follower (rate, 5.0f, 80.0f, true);
    for (int i = 0; i < input.getNumSamples(); ++i)
    {
        if (i == input.getNumSamples() / 2)
            switched.setSettings ({ 5.0f, 80.0f, true });
        const auto peak = std::abs (input.getSample (0, i)) * (i % 4000 < 300 ? 1.0f : 0.05f);
        const auto a = switched.process (peak);
        const auto b = always.process (peak);
        if (i >= input.getNumSamples() / 2)
            REQUIRE (a == b);
    }
}

TEST_CASE ("Envelope follower: a copy goes on exactly like the original", "[mod][dsp][follower][phase3]")
{
    const auto rate = 96000.0;
    auto a = follower (rate, 3.0f, 300.0f);
    const auto input = makeNoise (1, 20000, 0.9f, 8);
    for (int i = 0; i < 10000; ++i)
        a.process (std::abs (input.getSample (0, i)));
    EnvelopeFollower b;
    b.prepare (rate);
    b.copyStateFrom (a);
    for (int i = 10000; i < 20000; ++i)
        REQUIRE (a.process (std::abs (input.getSample (0, i))) == b.process (std::abs (input.getSample (0, i))));
}

//==============================================================================
TEST_CASE ("Envelope generator: the slope curve", "[mod][dsp][generator][phase3]")
{
    for (const auto slope : { -1.0f, -0.5f, 0.0f, 0.3f, 1.0f })
    {
        const auto k = EnvelopeGenerator::maxCurve * slope;
        INFO ("slope " << slope);
        CHECK (EnvelopeGenerator::curve (0.0f, k) == Catch::Approx (0.0f).margin (1.0e-6));
        CHECK (EnvelopeGenerator::curve (1.0f, k) == Catch::Approx (1.0f).margin (1.0e-6));
        float previous = -1.0f;
        for (int i = 0; i <= 100; ++i)
        {
            const auto u = (float) i / 100.0f;
            const auto y = EnvelopeGenerator::curve (u, k);
            CHECK (y >= previous); // always rising
            previous = y;
            CHECK (EnvelopeGenerator::inverseCurve (y, k) == Catch::Approx (u).margin (2.0e-3));
        }
    }
    CHECK (EnvelopeGenerator::curve (0.5f, 0.0f) == Catch::Approx (0.5f));
    CHECK (EnvelopeGenerator::curve (0.5f, -8.0f) > 0.9f); // negative: fast start
    CHECK (EnvelopeGenerator::curve (0.5f, 8.0f) < 0.1f);  // positive: slow start
}

TEST_CASE ("Envelope generator: delay, attack, decay, sustain, hold and release take their times", "[mod][dsp][generator][phase3]")
{
    for (const auto rate : allSampleRates)
    {
        INFO ("rate " << rate);
        auto g = generator (rate, stagesSettings());
        const auto loud = amplitudeOf (-6.0f);

        hold (g, 0.0f, 50.0, rate);
        CHECK (g.getStage() == Stage::idle);
        CHECK (g.getOutput() == 0.0f);

        // Delay: the value stays at 0 for 10 ms.
        hold (g, loud, 9.0, rate);
        CHECK (g.isGateOpen());
        CHECK (g.getStage() == Stage::delay);
        CHECK (g.getOutput() == 0.0f);
        CHECK (g.getStageProgress() == Catch::Approx (0.9f).margin (0.02));

        // Attack: straight up to 1 in 20 ms.
        hold (g, loud, 11.0, rate); // 10 ms into the attack
        CHECK (g.getStage() == Stage::attack);
        CHECK (g.getOutput() == Catch::Approx (0.5f).margin (0.01));
        CHECK (g.getStageProgress() == Catch::Approx (0.5f).margin (0.01));
        hold (g, loud, 10.0, rate);
        CHECK (g.getOutput() == Catch::Approx (1.0f).margin (0.01));

        // Decay: down to the sustain (0.5) in 50 ms, then sustain.
        hold (g, loud, 25.0, rate);
        CHECK (g.getStage() == Stage::decay);
        CHECK (g.getOutput() == Catch::Approx (0.75f).margin (0.01));
        hold (g, loud, 100.0, rate);
        CHECK (g.getStage() == Stage::sustain);
        CHECK (g.getOutput() == Catch::Approx (0.5f).margin (1.0e-4));

        // The input stops: the 20 ms peak hold keeps the gate open, then 30 ms of hold.
        hold (g, 0.0f, 19.0, rate);
        CHECK (g.isGateOpen());
        hold (g, 0.0f, 2.0, rate);
        CHECK_FALSE (g.isGateOpen());
        CHECK (g.getStage() == Stage::hold);
        hold (g, 0.0f, 28.0, rate);
        CHECK (g.getStage() == Stage::hold);
        CHECK (g.getOutput() == Catch::Approx (0.5f).margin (1.0e-4));

        // Release: from 0.5 to 0 in 100 ms, then idle.
        hold (g, 0.0f, 52.0, rate);
        CHECK (g.getStage() == Stage::release);
        CHECK (g.getOutput() == Catch::Approx (0.25f).margin (0.01));
        hold (g, 0.0f, 51.0, rate);
        CHECK (g.getStage() == Stage::idle);
        CHECK (g.getOutput() == 0.0f);
    }
}

TEST_CASE ("Envelope generator: slopes bend the stages", "[mod][dsp][generator][phase3]")
{
    const auto rate = 48000.0;
    const auto middleOfAttack = [rate] (float slope)
    {
        auto s = stagesSettings();
        s.delayMs = 0.0f;
        s.attackSlope = slope;
        auto g = generator (rate, s);
        return hold (g, 1.0f, 10.0, rate);
    };
    CHECK (middleOfAttack (0.0f) == Catch::Approx (0.5f).margin (0.01));
    CHECK (middleOfAttack (-0.5f) > 0.85f);
    CHECK (middleOfAttack (0.5f) < 0.15f);

    const auto middleOfRelease = [rate] (float slope)
    {
        auto s = stagesSettings();
        s.delayMs = 0.0f;
        s.holdMs = 0.0f;
        s.sustain = 1.0f;
        s.releaseSlope = slope;
        auto g = generator (rate, s);
        hold (g, 1.0f, 200.0, rate);
        hold (g, 0.0f, EnvelopeGenerator::peakWindowMs + 1.0, rate); // gate closes: release starts
        return hold (g, 0.0f, 49.0, rate);
    };
    CHECK (middleOfRelease (0.0f) == Catch::Approx (0.5f).margin (0.02));
    CHECK (middleOfRelease (-0.5f) < 0.15f); // falls fast first
    CHECK (middleOfRelease (0.5f) > 0.85f);  // falls slowly first
}

TEST_CASE ("Envelope generator: the gate has 3 dB of hysteresis", "[mod][dsp][generator][phase3]")
{
    const auto rate = 48000.0;
    auto s = stagesSettings();
    s.delayMs = 0.0f;
    auto g = generator (rate, s);

    int openings = 0;
    bool wasOpen = false;
    const auto play = [&] (float db, double ms)
    {
        for (int i = 0; i < samples (ms, rate); ++i)
        {
            g.process (amplitudeOf (db));
            if (g.isGateOpen() && ! wasOpen)
                ++openings;
            wasOpen = g.isGateOpen();
        }
    };

    play (-30.0f, 100.0);
    CHECK (openings == 0);
    // Hovering around the threshold, never 3 dB below it: one opening only.
    for (int i = 0; i < 6; ++i)
    {
        play (-23.0f, 100.0);
        play (-26.5f, 100.0);
    }
    CHECK (openings == 1);
    CHECK (g.isGateOpen());
    // 3 dB below: it closes; above again: it opens again.
    play (-27.5f, 100.0);
    CHECK_FALSE (g.isGateOpen());
    play (-23.0f, 50.0);
    CHECK (openings == 2);
}

TEST_CASE ("Envelope generator: a low note does not close the gate between half waves", "[mod][dsp][generator][phase3]")
{
    for (const auto rate : { 44100.0, 192000.0 })
    {
        auto s = stagesSettings();
        s.delayMs = 0.0f;
        auto g = generator (rate, s);
        const auto note = makeSine (1, samples (1000.0, rate), 30.0, rate, amplitudeOf (-12.0f));
        int openings = 0;
        bool wasOpen = false;
        for (int i = 0; i < note.getNumSamples(); ++i)
        {
            g.process (std::abs (note.getSample (0, i)));
            openings += g.isGateOpen() && ! wasOpen ? 1 : 0;
            wasOpen = g.isGateOpen();
            if (i > samples (100.0, rate))
                REQUIRE (g.isGateOpen());
        }
        CHECK (openings == 1);
        CHECK (g.getStage() == Stage::sustain);
    }
}

TEST_CASE ("Envelope generator: a new trigger restarts from the current value, without jumps", "[mod][dsp][generator][phase3]")
{
    const auto rate = 48000.0;
    for (const auto slope : { 0.0f, -0.6f, 0.6f })
    {
        for (const auto delay : { 0.0f, 15.0f })
        {
            INFO ("attack slope " << slope << ", delay " << delay << " ms");
            auto s = stagesSettings();
            s.attackSlope = slope;
            s.delayMs = delay;
            s.holdMs = 0.0f;
            auto g = generator (rate, s);

            // Bursts of different lengths: retriggers during attack, decay, release.
            float previous = 0.0f;
            float largestStep = 0.0f;
            int retriggers = 0;
            bool wasOpen = false;
            for (int burst = 0; burst < 12; ++burst)
            {
                const auto on = 8.0 + 9.0 * burst;
                const auto off = 5.0 + 11.0 * (burst % 5);
                for (int i = 0; i < samples (on + off, rate); ++i)
                {
                    const auto out = g.process (i < samples (on, rate) ? 0.5f : 0.0f);
                    if (g.isGateOpen() && ! wasOpen && previous > 0.05f)
                        ++retriggers;
                    wasOpen = g.isGateOpen();
                    largestStep = std::max (largestStep, std::abs (out - previous));
                    previous = out;
                }
            }
            CHECK (retriggers >= 5);
            // The steepest a stage can go: slope 0.6 → k = 4.8, curve' (1) ≈ 4.84, over 20 ms.
            CHECK (largestStep < 5.0f / (float) samples (20.0, rate));
        }
    }
}

TEST_CASE ("Envelope generator: neutral sustain range and sustain changes", "[mod][dsp][generator][phase3]")
{
    const auto rate = 48000.0;
    auto s = stagesSettings();
    s.delayMs = 0.0f;
    s.neutralSustain = true;
    auto g = generator (rate, s);

    CHECK (hold (g, 0.0f, 10.0, rate) == Catch::Approx (-0.5f));
    CHECK (hold (g, 1.0f, 20.0, rate) == Catch::Approx (0.5f).margin (0.01)); // top of the attack: 1 − sustain
    CHECK (hold (g, 1.0f, 200.0, rate) == Catch::Approx (0.0f).margin (1.0e-4)); // sustain: 0
    CHECK (g.getEnvelope() == Catch::Approx (0.5f).margin (1.0e-4));

    // Changing the sustain while sustaining glides over a few ms instead of jumping.
    s.neutralSustain = false;
    g.setSettings (s);
    auto before = g.getOutput();
    s.sustain = 0.2f;
    g.setSettings (s);
    float largestStep = 0.0f;
    for (int i = 0; i < samples (100.0, rate); ++i)
    {
        const auto out = g.process (1.0f);
        largestStep = std::max (largestStep, std::abs (out - before));
        before = out;
    }
    CHECK (largestStep < 0.01f);
    CHECK (g.getOutput() == Catch::Approx (0.2f).margin (1.0e-3));
}

TEST_CASE ("Envelope generator: a copy goes on exactly like the original", "[mod][dsp][generator][phase3]")
{
    const auto rate = 44100.0;
    auto s = stagesSettings();
    auto a = generator (rate, s);
    const auto input = makeNoise (1, 40000, 0.9f, 4);
    const auto peak = [&input] (int i) { return std::abs (input.getSample (0, i)) * (i % 9000 < 2500 ? 1.0f : 0.01f); };
    for (int i = 0; i < 20000; ++i)
        a.process (peak (i));
    EnvelopeGenerator b;
    b.prepare (rate);
    b.copyStateFrom (a);
    for (int i = 20000; i < 40000; ++i)
        REQUIRE (a.process (peak (i)) == b.process (peak (i)));
}
