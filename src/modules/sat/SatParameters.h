// SPDX-License-Identifier: AGPL-3.0-or-later
// Copyright (C) 2026 JoseFrMunoz
// This file is part of P.Melodies. See LICENSE for the full license text.

#pragma once

#include "dsp/sat/Crossover.h"
#include "dsp/sat/SaturationStyles.h"
#include "modules/sat/SatModulation.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>

namespace pm::sat
{

using dsp::sat::Style;

inline constexpr int maxBands = dsp::sat::maxBands;
inline constexpr int maxCrossovers = dsp::sat::maxCrossovers;
inline constexpr int numToneBands = 4; // graves, medios, agudos, presencia

// Ranges (§6).
inline constexpr float maxDriveDb = 24.0f;
inline constexpr float minFeedbackHz = 20.0f;
inline constexpr float maxFeedbackHz = 20000.0f;
inline constexpr float maxToneDb = 12.0f;
inline constexpr float maxLevelDb = 24.0f;

/** Crossover slots before the bands exist (Hz): only used when the band count grows from outside. */
inline constexpr std::array<float, maxCrossovers> defaultCrossovers { 120.0f, 500.0f, 2000.0f, 6000.0f, 12000.0f };

/** One band as the plugin parameters describe it. */
struct BandParameters
{
    Style style = dsp::sat::defaultStyle;
    float driveDb = 0.0f;
    float mix = 1.0f;       // 0..1
    float feedback = 0.0f;  // 0..1
    float feedbackHz = 1000.0f;
    float dynamics = 0.0f;  // −1..1
    std::array<float, numToneBands> toneDb {}; // low shelf, mid bell, high shelf, presence bell
    float levelDb = 0.0f;
    bool bypassed = false;

    /** True when the band can never change its signal with these settings. */
    bool isNeutral() const noexcept
    {
        if (bypassed)
            return true;
        if (levelDb > 0.0f || levelDb < 0.0f)
            return false;
        if (! (mix > 0.0f))
            return true; // all dry, at unity level
        for (const auto t : toneDb)
            if (t > 0.0f || t < 0.0f)
                return false;
        // With the drive at 0 a negative Dynamics can only lower it (it stays at 0); a positive
        // one would raise it on loud passages.
        return ! (driveDb > 0.0f) && ! (dynamics > 0.0f) && ! (feedback > 0.0f);
    }
};

/** Snapshot of everything the saturation needs, taken once per audio block. */
struct Parameters
{
    int numBands = 1;
    dsp::sat::CrossoverNetwork::SlopeIndices slopeIndices { dsp::sat::defaultSlopeIndex, dsp::sat::defaultSlopeIndex,
                                                            dsp::sat::defaultSlopeIndex, dsp::sat::defaultSlopeIndex,
                                                            dsp::sat::defaultSlopeIndex }; // one per crossover
    std::array<float, maxCrossovers> crossovers = defaultCrossovers;
    std::array<BandParameters, maxBands> bands {};
    int oversamplingIndex = 0;   // 0 = Off, 1 = 2x, 2 = 4x, 3 = 8x
    std::uint32_t soloMask = 0;  // bands heard in solo (bit b = band b); interface state, not saved
    mod::Settings modulation;    // sources and slots: saved in the state, not parameters (§12)
    int listenSource = -1;       // source whose input is heard ("Escuchar"); interface state, not saved

    bool isSoloActive() const noexcept { return (soloMask & ((1u << (unsigned) numBands) - 1u)) != 0; }
    bool isSoloed (int band) const noexcept { return (soloMask >> (unsigned) band) & 1u; }

    bool isNeutral() const noexcept
    {
        if (isSoloActive())
            return false;
        for (int b = 0; b < numBands; ++b)
            if (! bands[(size_t) b].isNeutral())
                return false;
        return true;
    }
};

/**
    The crossovers the audio uses: sorted, at least 1/3 octave apart and inside 20 Hz … the limit
    of the sample rate, whatever the parameters say (automation can send them anywhere).
*/
inline std::array<double, maxCrossovers> sanitiseCrossovers (const std::array<float, maxCrossovers>& wanted, int numBands,
                                                             double baseSampleRate) noexcept
{
    const auto count = std::clamp (numBands - 1, 0, maxCrossovers);
    const auto spacing = std::pow (2.0, dsp::sat::minCrossoverSpacingOctaves);
    const auto top = dsp::sat::crossoverLimit (baseSampleRate);

    std::array<double, maxCrossovers> hz {};
    for (int j = 0; j < maxCrossovers; ++j)
        hz[(size_t) j] = wanted[(size_t) j];

    // Each one inside its own room (so all of them fit), then in order going up.
    for (int j = 0; j < count; ++j)
    {
        const auto low = dsp::sat::minCrossoverHz * std::pow (spacing, j);
        const auto high = top / std::pow (spacing, count - 1 - j);
        hz[(size_t) j] = std::clamp (hz[(size_t) j], low, std::max (low, high));
        if (j > 0)
            hz[(size_t) j] = std::max (hz[(size_t) j], hz[(size_t) (j - 1)] * spacing);
    }
    for (int j = count; j < maxCrossovers; ++j)
        hz[(size_t) j] = count > 0 ? hz[(size_t) (count - 1)] : 1000.0;
    return hz;
}

} // namespace pm::sat
