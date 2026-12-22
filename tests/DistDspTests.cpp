// SPDX-License-Identifier: AGPL-3.0-or-later
// Copyright (C) 2026 JoseFrMunoz
// This file is part of P.Melodies. See LICENSE for the full license text.
//
// Phase 4 tests of the distortion curves (§7, §12 «Distorsión: respuestas de P.P.»): the
// transfer curve of each mode, the bitcrusher's levels and the sample and hold.

#include "dsp/dist/DistortionCurves.h"

#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>

#include <cmath>
#include <set>

using namespace pm::dsp::dist;

namespace
{
/** Inputs from −range to +range, including exact multiples of 1. */
template <typename Function>
void forEachInput (float range, Function&& f)
{
    constexpr int steps = 4000;
    for (int i = 0; i <= steps; ++i)
        f (-range + 2.0f * range * (float) i / (float) steps);
}
} // namespace

TEST_CASE ("Distortion curves: hard clip cuts at 0 dBFS and is the identity below", "[dist][dsp][phase4]")
{
    forEachInput (1.0f, [] (float u) { CHECK (hardClip (u) == u); });
    CHECK (hardClip (1.5f) == 1.0f);
    CHECK (hardClip (-250.0f) == -1.0f);
}

TEST_CASE ("Distortion curves: foldback reflects what passes 0 dBFS back inside, again and again", "[dist][dsp][phase4]")
{
    forEachInput (1.0f, [] (float u) { CHECK (foldback (u) == u); });
    CHECK (foldback (1.5f) == Catch::Approx (0.5f).margin (1.0e-6));
    CHECK (foldback (2.0f) == Catch::Approx (0.0f).margin (1.0e-6));
    CHECK (foldback (2.5f) == Catch::Approx (-0.5f).margin (1.0e-6));
    CHECK (foldback (3.0f) == Catch::Approx (-1.0f).margin (1.0e-6));
    CHECK (foldback (5.0f) == Catch::Approx (1.0f).margin (1.0e-6));
    CHECK (foldback (-1.5f) == Catch::Approx (-0.5f).margin (1.0e-6));
    // Odd symmetry and continuity everywhere.
    forEachInput (300.0f, [] (float u)
                  {
                      CHECK (foldback (-u) == Catch::Approx (-foldback (u)).margin (1.0e-4));
                      CHECK (std::abs (foldback (u)) <= 1.0f);
                  });
    for (float u = -10.0f; u < 10.0f; u += 0.001f)
        CHECK (std::abs (foldback (u + 0.001f) - foldback (u)) < 0.0045f);
}

TEST_CASE ("Distortion curves: the rectifier is full-wave, an even curve, with a soft clip", "[dist][dsp][phase4]")
{
    CHECK (rectifier (0.0f) == 0.0f);
    forEachInput (50.0f, [] (float u)
                  {
                      CHECK (rectifier (-u) == rectifier (u));
                      CHECK (rectifier (u) >= 0.0f);
                      CHECK (rectifier (u) <= 1.0f);
                  });
    // Soft: close to |u| for small signals, bent above.
    CHECK (rectifier (0.05f) == Catch::Approx (0.05f).epsilon (0.01));
    CHECK (rectifier (1.0f) < 0.8f);
    CHECK (rectifier (1.0f) > 0.7f);
}

TEST_CASE ("Distortion curves: fuzz is asymmetric, monotonic, bounded and nearly square when driven", "[dist][dsp][phase4]")
{
    CHECK (fuzz (0.0f) == Catch::Approx (0.0f).margin (1.0e-7));
    auto previous = fuzz (-100.0f);
    forEachInput (100.0f, [&previous] (float u)
                  {
                      const auto y = fuzz (u);
                      CHECK (y >= previous - 1.0e-7f);
                      CHECK (std::abs (y) <= 1.0f);
                      previous = y;
                  });
    // The two halves saturate at different levels (even harmonics).
    CHECK (std::abs (fuzz (20.0f) + fuzz (-20.0f)) > 0.2f);
    // It already colours a little at drive 0: more than unity gain for small signals.
    CHECK (fuzz (0.01f) / 0.01f > 1.2f);
    CHECK (fuzz (0.01f) / 0.01f < 1.6f);
    // Driven (+24 dB on a 0.5 peak), most of the wave sits at its ceilings.
    CHECK (fuzz (8.0f * 0.5f) == Catch::Approx (fuzz (100.0f)).margin (0.01));
}

TEST_CASE ("Distortion curves: the bitcrusher keeps silence silent and 16 bits is nearly transparent", "[dist][dsp][phase4]")
{
    CHECK (bitcrush (0.0f, bitStep (1.0f)) == 0.0f);
    CHECK (bitcrush (1.0e-9f, bitStep (16.0f)) == 0.0f);

    // 1 bit: three levels.
    std::set<float> levels;
    forEachInput (3.0f, [&levels] (float u) { levels.insert (bitcrush (u, bitStep (1.0f))); });
    CHECK (levels == std::set<float> { -1.0f, 0.0f, 1.0f });

    // 8 bits: 2·128 + 1 levels inside ±1.
    levels.clear();
    forEachInput (1.0f, [&levels] (float u) { levels.insert (bitcrush (u, bitStep (8.0f))); });
    CHECK (levels.size() == 257);

    // 16 bits: the error is at most half a step (−96 dBFS).
    forEachInput (1.0f, [] (float u) { CHECK (std::abs (bitcrush (u, bitStep (16.0f)) - u) <= 0.5f * bitStep (16.0f) + 1.0e-7f); });

    // Continuous bits: the step shrinks smoothly between whole values.
    CHECK (bitStep (8.5f) < bitStep (8.0f));
    CHECK (bitStep (8.5f) > bitStep (9.0f));
    CHECK (bitStep (0.0f) == bitStep (1.0f));
    CHECK (bitStep (40.0f) == bitStep (16.0f));
}

TEST_CASE ("Distortion curves: sample and hold takes a new value at the chosen rate", "[dist][dsp][phase4]")
{
    constexpr double fs = 48000.0;
    for (const auto rate : { 100.0, 1000.0, 11000.0, 30000.0 })
    {
        SampleHold hold;
        hold.reset();
        int changes = 0;
        auto last = std::nanf ("");
        for (int i = 0; i < (int) fs; ++i)
        {
            const auto y = hold.process ((float) i, rate / fs); // a ramp: every new value differs
            if (! (y == last))
                ++changes;
            last = y;
        }
        INFO ("rate " << rate);
        CHECK (changes == Catch::Approx (rate).margin (1.0));
    }

    // At or above the processing rate it passes the input through.
    SampleHold hold;
    hold.reset();
    for (int i = 0; i < 100; ++i)
        CHECK (hold.process ((float) i, 1.0) == (float) i);
}

TEST_CASE ("Distortion curves: every mode stays finite and within 0 dBFS for any input", "[dist][dsp][phase4]")
{
    for (int m = 0; m < numModes; ++m)
    {
        INFO ("mode " << m);
        for (const auto u : { 0.0f, 1.0e-30f, 0.5f, -0.5f, 1.0f, -1.0f, 7.3f, -250.0f, 1.0e6f, -1.0e30f })
        {
            const auto y = shape ((Mode) m, u, bitStep (4.0f));
            CHECK (std::isfinite (y));
            CHECK (std::abs (y) <= 1.0f);
        }
    }
}
