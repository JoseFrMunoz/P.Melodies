// SPDX-License-Identifier: AGPL-3.0-or-later
// Copyright (C) 2026 JoseFrMunoz
// This file is part of P.Melodies. See LICENSE for the full license text.

#pragma once

#include "dsp/sat/SaturationCurves.h"

#include <algorithm>
#include <cmath>

/**
    The static curves of the distortion modes (§7, §12 «Distorsión: respuestas de P.P.»,
    docs/dsp/distorsion.md).

    Each curve maps the driven sample u (the input after the pre filters, times the drive) to the
    distorted one. All of them stay within ±1, so the module never peaks above 0 dBFS before its
    tone and output. Downsample has no curve of its own: it holds samples in time (see
    Downsampler) after the same clip as the bitcrusher.

    Pure functions, no state: the audio and the transfer-curve display use the same code.
*/
namespace pm::dsp::dist
{

/** Distortion modes, in the order of the cards. The numeric values are stored in presets: never reorder them. */
enum class Mode : int
{
    hardClip = 0,
    foldback = 1,
    rectifier = 2,
    fuzz = 3,
    bitcrusher = 4,
    downsample = 5
};

inline constexpr int numModes = 6;
inline constexpr Mode defaultMode = Mode::hardClip;

// Ranges (§7) and defaults (§12, answer 10).
inline constexpr float maxDriveDb = 48.0f;
inline constexpr float maxToneDb = 12.0f;
inline constexpr float maxOutputDb = 24.0f;
inline constexpr float minPreHighPassHz = 20.0f;
inline constexpr float maxPreHighPassHz = 2000.0f;
inline constexpr float minPreLowPassHz = 1000.0f;
inline constexpr float maxPreLowPassHz = 20000.0f;
inline constexpr float minBits = 1.0f;
inline constexpr float maxBits = 16.0f;
inline constexpr float defaultBits = 8.0f;
inline constexpr float minRateHz = 100.0f;
inline constexpr float maxRateHz = 48000.0f;
inline constexpr float defaultRateHz = 11000.0f;
inline constexpr double tonePivotHz = 1000.0;

/** Recorte seco a ±1. */
inline float hardClip (float u) noexcept { return std::clamp (u, -1.0f, 1.0f); }

/**
    Triangle folding: whatever goes past ±1 is reflected back inside, and again each time it
    reaches the other side. Exactly the identity inside ±1.
*/
inline float foldback (float u) noexcept
{
    if (u >= -1.0f && u <= 1.0f)
        return u;
    if (! std::isfinite (u))
        return 0.0f;
    // Period 4: u = 1 → 1, 2 → 0, 3 → −1, 4 → 0, 5 → 1 …
    auto t = (u + 1.0f) * 0.25f;
    t -= std::floor (t);
    return 1.0f - 4.0f * std::abs (t - 0.5f);
}

/** Full-wave rectification (|u|: an octave up, even harmonics) followed by a soft clip. */
inline float rectifier (float u) noexcept { return sat::fastTanh (std::abs (u)); }

/**
    Transistor-like fuzz: a biased tanh, so the two halves of the wave saturate differently
    (even and odd harmonics), normalised so the curve goes through 0 and stays within ±1. It
    already colours a little at drive 0 (small-signal gain about +3 dB) and becomes nearly
    square when driven.
*/
inline constexpr float fuzzSteepness = 2.0f;
inline constexpr float fuzzBias = 0.15f;

inline float fuzz (float u) noexcept
{
    const auto offset = sat::fastTanh (fuzzSteepness * fuzzBias);
    return (sat::fastTanh (fuzzSteepness * (u + fuzzBias)) - offset) / (1.0f + offset);
}

/** Quantisation step for a (fractional) bit depth: 1 bit → 1 (levels −1, 0, 1), 16 bits → 2^−15. */
inline float bitStep (float bits) noexcept
{
    return std::exp2 (1.0f - std::clamp (bits, minBits, maxBits));
}

/**
    Mid-tread quantiser after a hard clip: zero is one of the levels, so silence stays silent.
    No dither (§12, answer 6).
*/
inline float bitcrush (float u, float step) noexcept
{
    const auto clipped = hardClip (u);
    return std::clamp (std::round (clipped / step) * step, -1.0f, 1.0f);
}

/** The static curve of a mode for the driven sample u. Downsample is the clip it starts with. */
inline float shape (Mode mode, float u, float step) noexcept
{
    switch (mode)
    {
        case Mode::hardClip: return hardClip (u);
        case Mode::foldback: return foldback (u);
        case Mode::rectifier: return rectifier (u);
        case Mode::fuzz: return fuzz (u);
        case Mode::bitcrusher: return bitcrush (u, step);
        case Mode::downsample: return hardClip (u);
    }
    return hardClip (u);
}

/** True when the mode changes even a signal below 0 dBFS at drive 0. */
constexpr bool colouresBelowFullScale (Mode mode) noexcept
{
    return mode == Mode::rectifier || mode == Mode::fuzz || mode == Mode::bitcrusher || mode == Mode::downsample;
}

/** Whether a mode uses the bits or the rate knob (the others show them disabled). */
constexpr bool usesBits (Mode mode) noexcept { return mode == Mode::bitcrusher; }
constexpr bool usesRate (Mode mode) noexcept { return mode == Mode::downsample; }

/**
    Sample and hold at a lower rate (the Downsample mode), one channel. A phase accumulator
    advances by rate / sampleRate each sample; each time it wraps, the held value takes the
    current input. Rates at or above the processing rate pass the input through.
*/
class SampleHold
{
public:
    void reset() noexcept
    {
        phase = 1.0;
        held = 0.0f;
    }

    /** increment = wanted rate / processing rate. */
    float process (float x, double increment) noexcept
    {
        if (increment >= 1.0)
        {
            phase = 1.0;
            held = x;
            return x;
        }
        phase += increment;
        if (phase >= 1.0)
        {
            phase -= std::floor (phase);
            held = x;
        }
        return held;
    }

private:
    double phase = 1.0; // ≥ 1 takes the first sample at once
    float held = 0.0f;
};

} // namespace pm::dsp::dist
