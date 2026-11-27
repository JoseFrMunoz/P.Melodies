// SPDX-License-Identifier: AGPL-3.0-or-later
// Copyright (C) 2026 JoseFrMunoz
// This file is part of P.Melodies. See LICENSE for the full license text.

#include "dsp/sat/SaturationStyles.h"

#include <algorithm>
#include <cmath>

namespace pm::dsp::sat
{

namespace
{
StyleTraits tape (float hardness, float emphasisDb, float bumpDb, float lossDb, float lossHz)
{
    StyleTraits t;
    t.curve = Curve::make (CurveShape::tanh);
    t.hardness = hardness;
    t.emphasis = Emphasis::highs;
    t.emphasisDb = emphasisDb;
    t.emphasisHz = 3000.0f;
    t.postBellDb = bumpDb;
    t.postBellHz = 90.0f;
    t.postBellQ = 0.9f;
    t.postShelfDb = lossDb;
    t.postShelfHz = lossHz;
    return t;
}

StyleTraits tube (float hardness, float bias, float topDb)
{
    StyleTraits t;
    t.curve = Curve::make (CurveShape::asymmetric, bias);
    t.hardness = hardness;
    t.postShelfDb = topDb;
    t.postShelfHz = 12000.0f;
    return t;
}

StyleTraits transformer (float hardness, float emphasisDb, float bumpDb)
{
    StyleTraits t;
    t.curve = Curve::make (CurveShape::algebraic);
    t.hardness = hardness;
    t.emphasis = Emphasis::lows;
    t.emphasisDb = emphasisDb;
    t.emphasisHz = 150.0f;
    t.postBellDb = bumpDb;
    t.postBellHz = 70.0f;
    t.postBellQ = 0.8f;
    return t;
}

StyleTraits plain (Curve curve, float hardness)
{
    StyleTraits t;
    t.curve = curve;
    t.hardness = hardness;
    return t;
}

StyleTraits amp (float hardness, float bias, float midDb, float midHz, float topDb, float topHz)
{
    StyleTraits t;
    t.curve = Curve::make (CurveShape::asymmetric, bias);
    t.hardness = hardness;
    t.preBellDb = midDb;
    t.preBellHz = midHz;
    t.preBellQ = 0.7f;
    t.postShelfDb = topDb;
    t.postShelfHz = topHz;
    return t;
}

const std::array<StyleTraits, numStyles>& table()
{
    static const std::array<StyleTraits, numStyles> styles {
        // Tape: highs pushed into the curve (and restored after), head bump, loss of highs.
        tape (0.35f, 4.0f, 0.0f, -1.0f, 10000.0f), // limpia
        tape (0.6f, 5.0f, 1.5f, -2.5f, 9000.0f),   // cálida
        tape (1.2f, 6.0f, 1.5f, -4.0f, 8000.0f),   // saturada
        // Tube: asymmetric curve (even harmonics), a softer top as it gets richer.
        tube (0.3f, 0.15f, 0.0f),  // limpia
        tube (0.6f, 0.3f, -1.0f),  // cálida
        tube (1.4f, 0.45f, -1.5f), // saturada
        // Transformer: lows pushed into a soft curve.
        transformer (0.4f, 6.0f, 0.0f), // suave
        transformer (0.9f, 9.0f, 1.0f), // grueso
        // Soft: neutral, no colour, from softer to harder.
        plain (Curve::make (CurveShape::arctan), 0.4f), // sutil
        plain (Curve::make (CurveShape::tanh), 0.7f),   // suave
        plain (Curve::make (CurveShape::cubic), 1.0f),  // fuerte
        // Clipper.
        plain (Curve::make (CurveShape::softKnee, 0.7f), 1.0f), // suave
        plain (Curve::make (CurveShape::hardClip), 1.0f),       // duro
        // Amp: preamp with more mids, a top cut that grows with the drive (no cabinet).
        amp (0.9f, 0.2f, 4.0f, 800.0f, -8.0f, 5000.0f),   // limpio
        amp (2.2f, 0.35f, 6.0f, 900.0f, -14.0f, 4500.0f), // crunch
    };
    return styles;
}
} // namespace

Family familyOf (Style style) noexcept
{
    switch (style)
    {
        case Style::tapeClean:
        case Style::tapeWarm:
        case Style::tapeSaturated:    return Family::tape;
        case Style::tubeClean:
        case Style::tubeWarm:
        case Style::tubeSaturated:    return Family::tube;
        case Style::transformerSoft:
        case Style::transformerThick: return Family::transformer;
        case Style::softSubtle:
        case Style::softSmooth:
        case Style::softStrong:       return Family::soft;
        case Style::clipperSoft:
        case Style::clipperHard:      return Family::clipper;
        case Style::ampClean:
        case Style::ampCrunch:        return Family::amp;
    }
    return Family::tape;
}

const StyleTraits& traitsOf (Style style) noexcept
{
    return table()[(size_t) std::clamp ((int) style, 0, numStyles - 1)];
}

float colourDepth (float driveDb) noexcept
{
    return std::clamp (driveDb / colourFullDepthDb, 0.0f, 1.0f);
}

float curveAmount (float driveDb, float hardness) noexcept
{
    return (std::pow (10.0f, std::max (0.0f, driveDb) / 20.0f) - 1.0f) * hardness;
}

const CompensationTable& CompensationTable::get()
{
    static const CompensationTable instance;
    return instance;
}

CompensationTable::CompensationTable() : gains ((size_t) (numStyles * numPoints), 1.0f)
{
    // One period of the reference sine, finely sampled: the RMS of the curve's output (without
    // its DC) is exact up to harmonics far above any that matter.
    constexpr int period = 512;
    const auto peak = std::sqrt (2.0) * std::pow (10.0, referenceRmsDb / 20.0);
    const auto inputRms = std::pow (10.0, referenceRmsDb / 20.0);

    for (int s = 0; s < numStyles; ++s)
    {
        const auto& traits = traitsOf ((Style) s);
        for (int p = 0; p < numPoints; ++p)
        {
            const auto amount = curveAmount ((float) p * stepDb, traits.hardness);
            double sum = 0.0, sumSquares = 0.0;
            for (int n = 0; n < period; ++n)
            {
                const auto x = (float) (peak * std::sin (2.0 * 3.14159265358979323846 * n / period));
                const auto y = (double) traits.curve.withAmount (x, amount);
                sum += y;
                sumSquares += y * y;
            }
            const auto mean = sum / period;
            const auto rms = std::sqrt (std::max (1.0e-30, sumSquares / period - mean * mean));
            // No drive, no curve: exactly unity, so a band at 0 dB leaves its signal untouched.
            gains[(size_t) (s * numPoints + p)] = p == 0 ? 1.0f : (float) (inputRms / rms);
        }
    }
}

float CompensationTable::gain (Style style, float driveDb) const noexcept
{
    const auto position = std::clamp (driveDb, 0.0f, maxDriveDb) / stepDb;
    const auto index = std::min ((int) position, numPoints - 2);
    const auto fraction = position - (float) index;
    const auto* row = gains.data() + (size_t) (std::clamp ((int) style, 0, numStyles - 1) * numPoints);
    return row[index] + fraction * (row[index + 1] - row[index]);
}

} // namespace pm::dsp::sat
