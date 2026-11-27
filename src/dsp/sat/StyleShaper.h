// SPDX-License-Identifier: AGPL-3.0-or-later
// Copyright (C) 2026 JoseFrMunoz
// This file is part of P.Melodies. See LICENSE for the full license text.

#pragma once

#include "dsp/eq/SvfCascade.h"
#include "dsp/sat/SaturationStyles.h"

#include <array>

namespace pm::dsp::sat
{

/**
    Runs one saturation style on up to two channels, each saturated on its own
    (docs/dsp/saturacion.md, §3):

        x ─ pre bell ─ emphasis ─ curve (amount) ─ de-emphasis ─┐
        └──────────────────────────────────────────────── − ────┴─ DC block ─ + x ─ × gain ─ post colour

    - The emphasis is a first-order shelf and its exact inverse (solved implicitly), so with the
      curve amount at 0 the chain is the identity.
    - Only the distortion residual goes through the DC blocker (10 Hz), so asymmetric curves
      leave no offset while the clean signal keeps its lowest frequencies.
    - The colour filters (pre bell, post bell and shelf) follow the colour depth (the drive
      knob); at depth 0 they are off.
*/
class StyleShaper
{
public:
    static constexpr int maxChannels = 2;
    static constexpr double dcBlockHz = 10.0;

    void prepare (double sampleRate) noexcept;

    /** Changes the style and clears the state. */
    void setStyle (Style newStyle) noexcept;
    Style getStyle() const noexcept { return style; }
    const StyleTraits& getTraits() const noexcept { return *traits; }

    void reset() noexcept;

    /** Colour depth (0–1). New colour filters are reached over rampSamples (0: at once). */
    void setColourDepth (float depth, int rampSamples) noexcept;

    /** One frame in place: `amount` is the curve amount, `gain` the compensation (linear). */
    void processFrame (float* frame, int numChannels, float amount, float gain) noexcept;

private:
    struct ColourFilter
    {
        eq::SvfCascade cascade;
        bool active = false;
    };

    void designColour (ColourFilter& filter, eq::FilterType type, float gainDb, float hz, float q, int rampSamples) noexcept;

    Style style = defaultStyle;
    const StyleTraits* traits = &traitsOf (defaultStyle);
    double sampleRate = 44100.0;

    float emphasisGain = 0.0f; // a: shelf = x + a·(HP or LP)
    float emphasisPole = 0.0f; // G of the TPT one-pole
    float dcPole = 0.0f;
    float depth = -1.0f;       // forces the first design

    std::array<float, maxChannels> preState {}, deState {}, dcState {};
    ColourFilter preBell, postBell, postShelf;
};

} // namespace pm::dsp::sat
