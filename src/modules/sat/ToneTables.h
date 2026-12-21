// SPDX-License-Identifier: AGPL-3.0-or-later
// Copyright (C) 2026 JoseFrMunoz
// This file is part of P.Melodies. See LICENSE for the full license text.

#pragma once

#include "dsp/OversamplingEngine.h"
#include "dsp/eq/EqFilterDesign.h"
#include "modules/sat/SatParameters.h"

#include <array>
#include <memory>

namespace pm::sat
{

/**
    The four tone filters of a band, designed in advance for every gain (in 0.25 dB steps) and
    every oversampling factor of a base sample rate (docs/dsp/saturacion.md, §13.5).

    A modulated tone knob moves all the time; designing its filter from scratch every 32 samples
    (eq::designBand(), several microseconds) would cost up to several times the whole saturation
    (measured before programming the modulation, §12). Looking it up here costs a few
    multiplications. Between two steps the coefficients are interpolated, which at 0.25 dB is
    indistinguishable from the exact design.

    Only modulated tone knobs use the tables; a knob that is not modulated keeps the exact design,
    so the sound without modulation does not change at all.

    Built on the message thread (forBaseRate()) and shared, read-only, by every instance that runs
    at the same base rate.
*/
class ToneTables
{
public:
    static constexpr float stepDb = 0.25f;
    static constexpr int numPoints = (int) (2.0f * maxToneDb / stepDb) + 1;
    static constexpr int numFactors = dsp::OversamplingEngine::numFactors;

    /** Tables for a base rate, built on first use. Not real-time safe. */
    static std::shared_ptr<const ToneTables> forBaseRate (double baseRate);

    /** Design of tone filter `tone` at `gainDb`, at base rate × 2^factorIndex (one section). */
    dsp::eq::DigitalBand lookup (int factorIndex, int tone, float gainDb) const noexcept;

    double getBaseRate() const noexcept { return baseRate; }

    explicit ToneTables (double baseRate);

private:
    struct Entry
    {
        float g = 0.0f, k = 0.0f, m0 = 1.0f, m1 = 0.0f, m2 = 0.0f;
    };

    double baseRate;
    std::array<std::array<std::array<Entry, numPoints>, numToneBands>, numFactors> entries {};
    std::array<bool, numToneBands> firstOrder {};
};

} // namespace pm::sat
