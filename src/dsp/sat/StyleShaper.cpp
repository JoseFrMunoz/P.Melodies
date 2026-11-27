// SPDX-License-Identifier: AGPL-3.0-or-later
// Copyright (C) 2026 JoseFrMunoz
// This file is part of P.Melodies. See LICENSE for the full license text.

#include "dsp/sat/StyleShaper.h"

#include <algorithm>
#include <cmath>

namespace pm::dsp::sat
{

namespace
{
constexpr double pi = 3.14159265358979323846;

float onePoleGain (double hz, double sampleRate) noexcept
{
    const auto g = std::tan (pi * std::min (hz, 0.45 * sampleRate) / sampleRate);
    return (float) (g / (1.0 + g));
}

/** TPT one-pole low-pass step. */
inline float lowPass (float gain, float& state, float x) noexcept
{
    const auto v = (x - state) * gain;
    const auto lp = v + state;
    state = lp + v;
    return lp;
}
} // namespace

void StyleShaper::prepare (double newSampleRate) noexcept
{
    sampleRate = newSampleRate;
    dcPole = onePoleGain (dcBlockHz, sampleRate);
    setStyle (style);
}

void StyleShaper::setStyle (Style newStyle) noexcept
{
    style = newStyle;
    traits = &traitsOf (style);
    emphasisGain = traits->emphasis == Emphasis::none ? 0.0f : std::pow (10.0f, traits->emphasisDb / 20.0f) - 1.0f;
    emphasisPole = onePoleGain (traits->emphasisHz, sampleRate);

    const auto currentDepth = depth;
    depth = -1.0f;
    reset();
    setColourDepth (std::max (0.0f, currentDepth), 0);
}

void StyleShaper::reset() noexcept
{
    preState.fill (0.0f);
    deState.fill (0.0f);
    dcState.fill (0.0f);
    for (auto* f : { &preBell, &postBell, &postShelf })
        f->cascade.reset();
}

void StyleShaper::designColour (ColourFilter& filter, eq::FilterType type, float gainDb, float hz, float q, int rampSamples) noexcept
{
    if (std::abs (gainDb) < 0.005f)
    {
        filter.active = false;
        return;
    }

    eq::BandSettings settings;
    settings.type = type;
    settings.frequency = hz;
    settings.gainDb = gainDb;
    settings.q = q;
    const auto ramp = filter.active ? rampSamples : 0;
    if (! filter.active)
        filter.cascade.reset();
    filter.cascade.setCoefficients (eq::designBand (settings, sampleRate), ramp);
    filter.active = true;
}

void StyleShaper::setColourDepth (float newDepth, int rampSamples) noexcept
{
    newDepth = std::clamp (newDepth, 0.0f, 1.0f);
    if (std::abs (newDepth - depth) < 1.0e-4f)
        return;
    depth = newDepth;

    const auto& t = *traits;
    designColour (preBell, eq::FilterType::bell, t.preBellDb * depth, t.preBellHz, t.preBellQ, rampSamples);
    designColour (postBell, eq::FilterType::bell, t.postBellDb * depth, t.postBellHz, t.postBellQ, rampSamples);
    designColour (postShelf, eq::FilterType::highShelf, t.postShelfDb * depth, t.postShelfHz, 0.7f, rampSamples);
}

void StyleShaper::processFrame (float* frame, int numChannels, float amount, float gain) noexcept
{
    const auto channels = std::min (numChannels, maxChannels);
    const auto& t = *traits;

    if (preBell.active)
        preBell.cascade.processFrame (frame, channels);

    const auto a = emphasisGain;
    const auto G = emphasisPole;
    const auto asymmetric = t.curve.isAsymmetric();

    for (int ch = 0; ch < channels; ++ch)
    {
        const auto c = (size_t) ch;
        const auto x = frame[ch];

        float y;
        switch (t.emphasis)
        {
            case Emphasis::highs:
            {
                // x + a·HP(x), and the exact inverse after the curve.
                const auto e = x + a * (x - lowPass (G, preState[c], x));
                const auto s = t.curve.withAmount (e, amount);
                y = (s + a * (1.0f - G) * deState[c]) / (1.0f + a * (1.0f - G));
                lowPass (G, deState[c], y);
                break;
            }
            case Emphasis::lows:
            {
                const auto e = x + a * lowPass (G, preState[c], x);
                const auto s = t.curve.withAmount (e, amount);
                y = (s - a * (1.0f - G) * deState[c]) / (1.0f + a * G);
                lowPass (G, deState[c], y);
                break;
            }
            case Emphasis::none:
            default:
                y = t.curve.withAmount (x, amount);
                break;
        }

        if (asymmetric)
        {
            const auto residual = y - x;
            y = x + residual - lowPass (dcPole, dcState[c], residual);
        }

        frame[ch] = y * gain;
    }

    if (postBell.active)
        postBell.cascade.processFrame (frame, channels);
    if (postShelf.active)
        postShelf.cascade.processFrame (frame, channels);
}

} // namespace pm::dsp::sat
