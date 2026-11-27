// SPDX-License-Identifier: AGPL-3.0-or-later
// Copyright (C) 2026 JoseFrMunoz
// This file is part of P.Melodies. See LICENSE for the full license text.

#pragma once

#include "dsp/sat/SaturationCurves.h"

#include <array>
#include <vector>

/**
    The saturation styles (§6, answers in §12; design in docs/dsp/saturacion.md, §2–3).

    A style is a curve from SaturationCurves.h plus how hard the drive pushes into it, and an
    optional linear colour around it:
    - emphasis: a first-order shelf before the curve and its exact inverse after it, so one part
      of the spectrum saturates more without changing the clean sound (tape: the highs;
      transformer: the lows);
    - a bell before the curve that stays (the amp's mids);
    - a bell and a high shelf after the curve (tape head bump and loss of highs, the amp's top cut).
    The colour grows with the drive knob (none at 0 dB, all of it at 24 dB), so with the drive at
    0 no style changes the sound.
*/
namespace pm::dsp::sat
{

/** The 15 styles of the selector grid. The numeric values are stored in presets: never reorder. */
enum class Style : int
{
    tapeClean = 0,
    tapeWarm,
    tapeSaturated,
    tubeClean,
    tubeWarm,
    tubeSaturated,
    transformerSoft,
    transformerThick,
    softSubtle,
    softSmooth,
    softStrong,
    clipperSoft,
    clipperHard,
    ampClean,
    ampCrunch
};

inline constexpr int numStyles = 15;
inline constexpr Style defaultStyle = Style::tapeWarm;

/** The six families of the grid (screen 03b). */
enum class Family : int
{
    tape = 0,
    tube,
    transformer,
    soft,
    clipper,
    amp
};

inline constexpr int numFamilies = 6;

Family familyOf (Style style) noexcept;

enum class Emphasis
{
    none,
    highs,
    lows
};

struct StyleTraits
{
    Curve curve;
    float hardness = 1.0f; // curve amount = (drive gain − 1) × hardness

    Emphasis emphasis = Emphasis::none;
    float emphasisDb = 0.0f; // boost before the curve, removed after it
    float emphasisHz = 1000.0f;

    // Colour at full depth (drive 24 dB and above), in dB; 0 = none.
    float preBellDb = 0.0f;   // before the curve, stays (the amp's mids)
    float preBellHz = 1000.0f;
    float preBellQ = 0.7f;
    float postBellDb = 0.0f;  // after the curve (tape and transformer head bump)
    float postBellHz = 100.0f;
    float postBellQ = 0.9f;
    float postShelfDb = 0.0f; // after the curve: high shelf (loss of highs, amp top cut)
    float postShelfHz = 8000.0f;
};

const StyleTraits& traitsOf (Style style) noexcept;

inline constexpr float colourFullDepthDb = 24.0f;

/** Colour depth for a drive knob value: 0 at 0 dB, 1 from 24 dB on. */
float colourDepth (float driveDb) noexcept;

/** Curve amount for a drive (dB, ≥ 0) and a style hardness: 0 at 0 dB. */
float curveAmount (float driveDb, float hardness) noexcept;

/**
    Automatic level compensation (answer 2 of §12): the gain that keeps the RMS level of a sine at
    −18 dBFS RMS (the usual analog reference level) through each style's curve, for every drive.
    Built once, outside the audio thread (get() from prepare()); lookups are real-time safe.
*/
class CompensationTable
{
public:
    static constexpr float maxDriveDb = 36.0f; // knob (24 dB) plus the dynamics range (12 dB)
    static constexpr float stepDb = 0.25f;
    static constexpr int numPoints = 145;      // 0 … 36 dB
    static constexpr double referenceRmsDb = -18.0;

    /** The shared table (built on the first call; not real-time safe the first time). */
    static const CompensationTable& get();

    /** Linear gain for a style at a drive (interpolated). */
    float gain (Style style, float driveDb) const noexcept;

private:
    CompensationTable();

    std::vector<float> gains; // numStyles × numPoints
};

} // namespace pm::dsp::sat
