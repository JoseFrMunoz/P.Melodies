// SPDX-License-Identifier: AGPL-3.0-or-later
// Copyright (C) 2026 JoseFrMunoz
// This file is part of P.Melodies. See LICENSE for the full license text.

#pragma once

#include "dsp/comp/CompressorDynamics.h"

#include <algorithm>

namespace pm::dsp::mod
{

/** Level in dB that gives the output 0, and the one that gives 1 (§12, answer 8). */
inline constexpr float bottomDb = -60.0f;
inline constexpr float topDb = 0.0f;
inline constexpr float floorDb = -100.0f;

/** dB → 0 … 1 between bottomDb and topDb. */
inline float unitFromDb (float db) noexcept
{
    return std::clamp ((db - bottomDb) / (topDb - bottomDb), 0.0f, 1.0f);
}

/** Linear amplitude → dB, with a floor. */
float toDb (float amplitude) noexcept;

/**
    Envelope follower (docs/dsp/saturacion.md, §13.2). Runs at the base sample rate, one sample of
    input level at a time (the peak of the loudest channel).

        level ─ peaks held 5 ms ─ dB ─┬─ attack / release (envelope mode) ─────────────── 0…1
                                      └─ fast − slow envelope, ≥ 0 (transient mode) ─ attack / release ─ 0…1

    - Envelope mode: the level in dB goes through a one-pole smoother with two speeds ("smooth
      branching", as the compressor's detector): a step covers 63 % of its size in the attack
      time going up, in the release time going down. −60 dB or less gives 0, 0 dB gives 1.
    - Transient mode: a fast envelope (0.5 ms up, 20 ms down) minus a slow one (25 ms up, 20 ms
      down), both on the 0…1 scale, kept when positive. A steady sound gives 0; a hit gives a
      peak as high as the hit is loud. The result is then smoothed by the attack and release.
    - Peaks are held over 5 ms first, so a steady tone gives a steady level instead of
      following each half wave.

    No allocation after prepare().
*/
class EnvelopeFollower
{
public:
    struct Settings
    {
        float attackMs = 10.0f;
        float releaseMs = 150.0f;
        bool transient = false;
    };

    static constexpr double peakWindowMs = 5.0;
    static constexpr double fastAttackMs = 0.5, fastReleaseMs = 20.0;
    static constexpr double slowAttackMs = 25.0, slowReleaseMs = 20.0;

    /** Allocates for base rates up to maxSampleRate. */
    void prepare (double maxSampleRate);
    void setSampleRate (double baseRate) noexcept;
    void setSettings (const Settings& settings) noexcept;
    void reset() noexcept;

    /** One base-rate sample of input level (linear peak, ≥ 0). Returns the output (0…1). */
    float process (float peak) noexcept;

    float getOutput() const noexcept { return output; }

    /** Input level after the peak hold (dB), for the interface. */
    float getInputDb() const noexcept { return levelDb; }

    void copyStateFrom (const EnvelopeFollower& other) noexcept;

private:
    float coefficient (double milliseconds) const noexcept;
    void updateCoefficients() noexcept;

    double sampleRate = 44100.0;
    Settings settings;
    float attack = 1.0f, release = 1.0f;
    float fastUp = 1.0f, fastDown = 1.0f, slowUp = 1.0f, slowDown = 1.0f;

    comp::SlidingMaximum peaks;
    float levelDb = floorDb;
    float envelopeDb = floorDb;
    float fast = 0.0f, slow = 0.0f, transientOutput = 0.0f; // transient mode, 0…1
    float output = 0.0f;
};

} // namespace pm::dsp::mod
