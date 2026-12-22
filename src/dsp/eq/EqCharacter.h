// SPDX-License-Identifier: AGPL-3.0-or-later
// Copyright (C) 2026 JoseFrMunoz
// This file is part of P.Melodies. See LICENSE for the full license text.

#pragma once

#include "dsp/eq/EqFilterDesign.h"

#include <juce_core/juce_core.h>

#include <array>
#include <cmath>

namespace pm::dsp::eq
{

/**
    How much a band's character colours its zone, from 0 (nothing) to 1, given its current
    settings (P.P.'s answers of 2026-12-22, docs/dsp/eq.md):
    - Bell, shelves: grows with the boost, from 0 at 0 dB to 1 at +6 dB and above (the level of
      the zone keeps growing with more boost, so the colour does too). Cuts of gain: nothing.
    - Tilt shelf: the same with the side it raises (highs for a positive gain, lows for a negative one).
    - Low and high cuts, notch and band pass have no gain: a fixed, small amount.
    The display uses the same value to tint the band's fill.
*/
inline double characterAmount (const BandSettings& s) noexcept
{
    constexpr double fullBoostDb = 6.0;
    constexpr double filterAmount = 0.5;
    switch (s.type)
    {
        case FilterType::bell:
        case FilterType::lowShelf:
        case FilterType::highShelf: return juce::jlimit (0.0, 1.0, s.gainDb / fullBoostDb);
        case FilterType::tiltShelf: return juce::jlimit (0.0, 1.0, std::abs (s.gainDb) / fullBoostDb);
        case FilterType::lowCut:
        case FilterType::highCut:
        case FilterType::notch:
        case FilterType::bandPass: return filterAmount;
    }
    return 0.0;
}

/**
    The Subtle or Warm character of one EQ band (§4; per band since P.P.'s review of 2026-12-22):
    a gentle, level-dependent saturation of the band's zone, added to the band's output, without
    oversampling so the EQ keeps zero latency.

    The zone is the part of the spectrum the band acts on, taken from the band's output with one
    state-variable filter (Simper 2013):
    - bell, notch, band pass: a band pass at the band frequency with the band's Q;
    - low shelf: the lows below its frequency; high shelf: the highs above it;
    - tilt shelf: the side it raises;
    - low and high cuts: the edge, a band pass at the cut-off (with the cut's resonance).
    Because the zone comes from the band's output, a boost feeds the curve more level and a notch
    or a cut leaves little there to saturate.

    Only the distortion residual of the zone is added, so the rest of the spectrum and the clean
    path stay exact:
        y = band + amount · DC-block(DE(sat(d) - d)),  d = PE(zone)
    and a Clean band costs nothing. Low-order polynomials generate mainly the 2nd and 3rd
    harmonics, which keeps the aliasing far below audibility at normal levels.

    - Subtle (transformer): odd harmonics (cubic), with the lows pushed +6 dB into the curve so
      they colour more. About 1 % THD for a +6 dB bell at 1 kHz fed a tone at -12 dBFS.
    - Warm (tube): mainly the 2nd harmonic (asymmetric curve) plus a little 3rd. About 3 % there.
    - Both: the top end is lowered before the curve (a shelf from 2 kHz down to -18 dB) and
      restored after, so high frequencies alias far less (a loud 10 kHz tone through a +6 dB
      bell: aliasing more than 75 dB below it).

    Switching modes crossfades the residuals over 20 ms; the zone and the amount move in small
    linear ramps, so nothing steps.
*/
class EqCharacter
{
public:
    enum class Mode
    {
        clean,
        subtle,
        warm
    };

    static constexpr double fadeSeconds = 0.020;
    static constexpr int maxChannels = 2;

    void prepare (double newSampleRate) noexcept
    {
        sampleRate = newSampleRate;
        fadeStep = (float) (1.0 / (fadeSeconds * sampleRate));
        voices[0].prepare (sampleRate, true);
        voices[1].prepare (sampleRate, false);
        reset();
    }

    /** Clears the filter states and jumps to the targets (mode, zone and amount). */
    void reset() noexcept
    {
        for (auto& v : voices)
        {
            v.reset();
            v.weight = v.target;
        }
        zoneState.fill ({});
        mix = mixTarget;
        mixStep = {};
        amount = amountTarget;
        amountStep = 0.0f;
        rampRemaining = 0;
    }

    void setMode (Mode newMode) noexcept
    {
        voices[0].target = newMode == Mode::subtle ? 1.0f : 0.0f;
        voices[1].target = newMode == Mode::warm ? 1.0f : 0.0f;
    }

    /** Jumps to the current mode without a crossfade (after a reset or a state copy). */
    void skipFade() noexcept
    {
        for (auto& v : voices)
            v.weight = v.target;
    }

    /** True when the output is exactly the band's output (Clean, and no fade under way). */
    bool isClean() const noexcept
    {
        for (const auto& v : voices)
            if (v.weight > 0.0f || v.target > 0.0f)
                return false;
        return true;
    }

    /** True while the mode crossfades. */
    bool isFading() const noexcept
    {
        for (const auto& v : voices)
            if (! juce::exactlyEqual (v.weight, v.target))
                return true;
        return false;
    }

    /**
        New zone and amount for the band's current settings. The zone's frequency and Q are
        taken at once (the filter's state does not jump); which part of the spectrum it takes
        and the amount reach their new values linearly over `rampSamples` (at once with 0).
    */
    void setZone (const BandSettings& band, int rampSamples) noexcept
    {
        const auto hz = juce::jlimit (minFrequency, frequencyLimit (sampleRate), band.frequency);
        g = (float) std::tan (juce::MathConstants<double>::pi * hz / sampleRate);

        auto q = juce::MathConstants<double>::sqrt2 * 0.5; // shelves and plain cuts
        Mix next;
        switch (band.type)
        {
            case FilterType::lowShelf: next = lowPass(); break;
            case FilterType::highShelf: next = highPass(); break;
            case FilterType::tiltShelf: next = band.gainDb >= 0.0 ? highPass() : lowPass(); break;
            case FilterType::lowCut:
            case FilterType::highCut:
                if (usesQ (band.type, band.slopeIndex))
                    q = band.q;
                next = bandPass();
                break;
            case FilterType::bell:
            case FilterType::notch:
            case FilterType::bandPass:
                q = band.q;
                next = bandPass();
                break;
        }
        k = (float) (1.0 / juce::jlimit (minQ, maxQ, q));
        next.band *= k; // unity gain at the centre of the band pass, -k for the high pass
        a1 = 1.0f / (1.0f + g * (g + k));
        a2 = g * a1;
        a3 = g * a2;

        mixTarget = next;
        amountTarget = (float) characterAmount (band);
        if (rampSamples > 0)
        {
            const auto scale = 1.0f / (float) rampSamples;
            mixStep = { (mixTarget.input - mix.input) * scale, (mixTarget.band - mix.band) * scale, (mixTarget.low - mix.low) * scale };
            amountStep = (amountTarget - amount) * scale;
            rampRemaining = rampSamples;
        }
        else
        {
            mix = mixTarget;
            amount = amountTarget;
            rampRemaining = 0;
        }
    }

    /** Adds the residual of one sample on every channel (frame[0 .. numChannels)) in place. */
    void processFrame (float* frame, int numChannels) noexcept
    {
        if (rampRemaining > 0)
        {
            if (--rampRemaining == 0)
            {
                mix = mixTarget;
                amount = amountTarget;
            }
            else
            {
                mix.input += mixStep.input;
                mix.band += mixStep.band;
                mix.low += mixStep.low;
                amount += amountStep;
            }
        }

        for (auto& v : voices)
            v.weight = v.target > v.weight ? juce::jmin (v.target, v.weight + fadeStep) : juce::jmax (v.target, v.weight - fadeStep);

        if (amount <= 0.0f && rampRemaining == 0)
            return; // a cut of gain or a flat band: nothing to add (the zone restarts when it ramps up)

        const auto channels = juce::jmin (numChannels, maxChannels);
        for (int ch = 0; ch < channels; ++ch)
        {
            // The zone: one TPT state-variable filter on the band's output.
            auto& s = zoneState[(size_t) ch];
            const auto x = frame[ch];
            const auto v3 = x - s[1];
            const auto v1 = a1 * s[0] + a2 * v3;
            const auto v2 = s[1] + a2 * s[0] + a3 * v3;
            s[0] = 2.0f * v1 - s[0];
            s[1] = 2.0f * v2 - s[1];
            const auto zone = mix.input * x + mix.band * v1 + mix.low * v2;

            auto residual = 0.0f;
            for (auto& v : voices)
                if (v.weight > 0.0f)
                    residual += v.weight * v.residual (zone, v.state[(size_t) ch]);
            frame[ch] = x + amount * residual;
        }

        for (auto& v : voices)
            if (v.weight <= 0.0f && v.target <= 0.0f && v.active)
                v.reset(); // silent from now on: start from rest next time
    }

private:
    /** Which part of the state-variable filter is the zone: input·x + band·v1 + low·v2. */
    struct Mix
    {
        float input = 0.0f, band = 0.0f, low = 0.0f;
    };

    static Mix bandPass() noexcept { return { 0.0f, 1.0f, 0.0f }; } // ×k
    static Mix lowPass() noexcept { return { 0.0f, 0.0f, 1.0f }; }
    static Mix highPass() noexcept { return { 1.0f, -1.0f, -1.0f }; } // x - k·v1 - v2

    /** First-order filter in direct form (fixed coefficients, so no modulation concerns). */
    struct FirstOrder
    {
        double b0 = 1.0, b1 = 0.0, a1 = 0.0;

        /** Shelf with gain `dcGain` below `hz` and 1 above (or the opposite for highShelf), bilinear. */
        static FirstOrder shelf (double hz, double gain, bool highShelf, double sampleRate) noexcept
        {
            // Analog: low shelf (s + g·w)/(s + w), high shelf (g·s + w)/(s + w), with w = 2·pi·hz.
            const auto k = std::tan (juce::MathConstants<double>::pi * hz / sampleRate); // prewarped w·T/2
            const auto num0 = highShelf ? gain : 1.0;  // coefficient of s
            const auto num1 = highShelf ? 1.0 : gain;  // coefficient of w
            const auto norm = 1.0 / (1.0 + k);
            FirstOrder f;
            f.b0 = (num0 + num1 * k) * norm;
            f.b1 = (num1 * k - num0) * norm;
            f.a1 = (k - 1.0) * norm;
            return f;
        }

        FirstOrder inverse() const noexcept
        {
            FirstOrder f;
            f.b0 = 1.0 / b0;
            f.b1 = a1 / b0;
            f.a1 = b1 / b0;
            return f;
        }

        /** Single-precision copy for the audio loop. */
        struct Fast
        {
            float b0 = 1.0f, b1 = 0.0f, a1 = 0.0f;

            float process (float x, float& z) const noexcept
            {
                // Transposed direct form II: y = b0·x + z; z = b1·x - a1·y.
                const auto y = b0 * x + z;
                z = b1 * x - a1 * y;
                return y;
            }
        };

        Fast fast() const noexcept { return { (float) b0, (float) b1, (float) a1 }; }
    };

    struct ChannelState
    {
        float lowPre = 0.0f, highPre = 0.0f, lowDe = 0.0f, highDe = 0.0f, dc = 0.0f;
    };

    struct Voice
    {
        FirstOrder::Fast lowEmphasis, highEmphasis, lowDeEmphasis, highDeEmphasis, dcBlock;
        float c2 = 0.0f, c3 = 0.0f;   // polynomial u + c2·u² - c3·u³
        float lower = -1.0f, upper = 1.0f; // where its slope reaches 0: beyond, it holds its value
        float lowerValue = 0.0f, upperValue = 0.0f;
        std::array<ChannelState, maxChannels> state {};
        float weight = 0.0f, target = 0.0f;
        bool active = false; // its state is not at rest

        void prepare (double sampleRate, bool subtle) noexcept
        {
            const auto low = FirstOrder::shelf (150.0, subtle ? 2.0 : 1.0, false, sampleRate); // +6 dB lows (Subtle)
            const auto high = FirstOrder::shelf (2000.0, 0.125, true, sampleRate);           // highs down, to -18 dB
            lowEmphasis = low.fast();
            highEmphasis = high.fast();
            lowDeEmphasis = low.inverse().fast();
            highDeEmphasis = high.inverse().fast();
            dcBlock = FirstOrder::shelf (5.0, 0.0, false, sampleRate).fast(); // high-pass: gain 0 below 5 Hz

            const auto a = subtle ? 0.0 : warmC2;
            const auto b = subtle ? subtleC3 : warmC3;
            c2 = (float) a;
            c3 = (float) b;

            // Slope 1 + 2·c2·u - 3·c3·u² = 0 at the curve's limits.
            const auto root = std::sqrt (4.0 * a * a + 12.0 * b);
            upper = (float) ((2.0 * a + root) / (6.0 * b));
            lower = (float) ((2.0 * a - root) / (6.0 * b));
            upperValue = curve (upper);
            lowerValue = curve (lower);
        }

        float curve (float u) const noexcept { return u + u * u * (c2 - c3 * u); }

        void reset() noexcept
        {
            state.fill ({});
            active = false;
        }

        float residual (float x, ChannelState& s) noexcept
        {
            active = true;
            const auto u = highEmphasis.process (lowEmphasis.process (x, s.lowPre), s.highPre);
            const auto shaped = u >= upper ? upperValue : (u <= lower ? lowerValue : curve (u));
            const auto r = shaped - u;
            return dcBlock.process (lowDeEmphasis.process (highDeEmphasis.process (r, s.highDe), s.lowDe), s.dc);
        }
    };

    // Curves (tuned against the THD targets in tests/EqModuleTests.cpp).
    static constexpr double subtleC3 = 0.11;
    static constexpr double warmC2 = 0.103;
    static constexpr double warmC3 = 0.052;

    double sampleRate = 44100.0;
    float fadeStep = 1.0f;
    std::array<Voice, 2> voices {}; // 0: Subtle, 1: Warm

    // Zone filter (shared by the voices) and its output mix.
    float g = 0.0f, k = 1.0f, a1 = 1.0f, a2 = 0.0f, a3 = 0.0f;
    std::array<std::array<float, 2>, maxChannels> zoneState {};
    Mix mix, mixTarget, mixStep;
    float amount = 0.0f, amountTarget = 0.0f, amountStep = 0.0f;
    int rampRemaining = 0;
};

} // namespace pm::dsp::eq
