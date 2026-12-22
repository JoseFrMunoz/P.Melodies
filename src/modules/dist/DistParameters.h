// SPDX-License-Identifier: AGPL-3.0-or-later
// Copyright (C) 2026 JoseFrMunoz
// This file is part of P.Melodies. See LICENSE for the full license text.

#pragma once

#include "dsp/dist/DistortionCurves.h"

namespace pm::dist
{

using dsp::dist::Mode;

/** Snapshot of everything the distortion needs, taken once per audio block. */
struct Parameters
{
    Mode mode = dsp::dist::defaultMode;
    float preHighPassHz = dsp::dist::minPreHighPassHz;
    float preLowPassHz = dsp::dist::maxPreLowPassHz;
    float driveDb = 0.0f;
    float toneDb = 0.0f;
    float mix = 1.0f; // 0..1
    float outputDb = 0.0f;
    float bits = dsp::dist::defaultBits;
    float rateHz = dsp::dist::defaultRateHz;
    int oversamplingIndex = 0; // 0 = Off, 1 = 2x, 2 = 4x, 3 = 8x

    /** All dry at unity level: the module output is its input (bit-exact). */
    bool isNeutral() const noexcept { return ! (mix > 0.0f) && ! (outputDb > 0.0f) && ! (outputDb < 0.0f); }

    /** The pre filters do nothing at the ends of their ranges (§12, answer 5). */
    bool isHighPassOn() const noexcept { return preHighPassHz > dsp::dist::minPreHighPassHz; }
    bool isLowPassOn() const noexcept { return preLowPassHz < dsp::dist::maxPreLowPassHz; }
};

} // namespace pm::dist
