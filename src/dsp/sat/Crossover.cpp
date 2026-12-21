// SPDX-License-Identifier: AGPL-3.0-or-later
// Copyright (C) 2026 JoseFrMunoz
// This file is part of P.Melodies. See LICENSE for the full license text.

#include "dsp/sat/Crossover.h"

#include <algorithm>
#include <cmath>

namespace pm::dsp::sat
{

namespace
{
constexpr double pi = 3.14159265358979323846;

// Damping (k = 1/Q) of the Butterworth sections: 2nd order, and the two of the 4th order.
constexpr double kButterworth2 = 1.4142135623730951;  // √2
constexpr double kButterworth4a = 1.8477590650225735; // 2 cos (π/8)
constexpr double kButterworth4b = 0.7653668647301796; // 2 cos (3π/8)

enum Slope
{
    slope6 = 0,
    slope12 = 1,
    slope24 = 2,
    slope48 = 3
};

/** One TPT state-variable step (Simper 2013): low-pass, band-pass and high-pass outputs. */
inline void svf (const auto& c, auto& s, double x, double& lp, double& bp, double& hp) noexcept
{
    const auto v3 = x - s.s2;
    const auto v1 = c.a1 * s.s1 + c.a2 * v3;
    const auto v2 = s.s2 + c.a2 * s.s1 + c.a3 * v3;
    s.s1 = 2.0 * v1 - s.s1;
    s.s2 = 2.0 * v2 - s.s2;
    lp = v2;
    bp = v1;
    hp = x - c.k * v1 - v2;
}

inline double svfLowPass (const auto& c, auto& s, double x) noexcept
{
    double lp, bp, hp;
    svf (c, s, x, lp, bp, hp);
    return lp;
}

inline double svfHighPass (const auto& c, auto& s, double x) noexcept
{
    double lp, bp, hp;
    svf (c, s, x, lp, bp, hp);
    return hp;
}

/** Allpass from one state-variable section: LP − k·BP + HP = x − 2k·BP. */
inline double svfAllpass (const auto& c, auto& s, double x) noexcept
{
    double lp, bp, hp;
    svf (c, s, x, lp, bp, hp);
    return x - 2.0 * c.k * bp;
}

/** TPT one-pole low-pass; the state lives in s.s1. */
inline double onePoleLowPass (double gain, auto& s, double x) noexcept
{
    const auto v = (x - s.s1) * gain;
    const auto lp = v + s.s1;
    s.s1 = lp + v;
    return lp;
}

template <typename SectionType>
void design (SectionType& section, double g, double k) noexcept
{
    section.k = k;
    section.a1 = 1.0 / (1.0 + g * (g + k));
    section.a2 = g * section.a1;
    section.a3 = g * section.a2;
}
} // namespace

double crossoverLimit (double baseSampleRate) noexcept
{
    return std::min (maxCrossoverHz, 0.45 * baseSampleRate);
}

void CrossoverNetwork::prepare (double newSampleRate) noexcept
{
    sampleRate = newSampleRate;
    glideLength = std::max (1, (int) std::lround (glideSeconds * sampleRate));
    for (int j = 0; j < maxCrossovers; ++j)
        logFrequency[(size_t) j] = logTarget[(size_t) j] = std::log (1000.0);
    glideRemaining = 0;
    modulation = modulationTarget = modulationStep = {};
    modulationRemaining = 0;
    modulationActive = false;
    setModulationRange (minCrossoverHz, crossoverLimit (sampleRate));
    updateCoefficients();
    reset();
}

void CrossoverNetwork::setModulationRange (double lowestHz, double highestHz) noexcept
{
    lowestLog = std::log (std::max (1.0, lowestHz));
    highestLog = std::log (std::clamp (highestHz, lowestHz, 0.49 * sampleRate));
}

void CrossoverNetwork::setModulation (const std::array<double, maxCrossovers>& octaves, int rampSamples) noexcept
{
    constexpr double ln2 = 0.69314718055994530942;
    auto any = false;
    for (size_t j = 0; j < (size_t) maxCrossovers; ++j)
    {
        modulationTarget[j] = std::isfinite (octaves[j]) ? octaves[j] * ln2 : 0.0;
        any = any || modulationTarget[j] > 0.0 || modulationTarget[j] < 0.0 || modulation[j] > 0.0 || modulation[j] < 0.0;
    }

    if (! any)
    {
        // Already at rest: nothing to do (and nothing changes the unmodulated path).
        if (modulationActive)
        {
            modulationActive = false;
            updateCoefficients();
        }
        modulationRemaining = 0;
        return;
    }

    modulationActive = true;
    if (rampSamples <= 0)
    {
        modulation = modulationTarget;
        modulationRemaining = 0;
        updateCoefficients();
        return;
    }

    for (size_t j = 0; j < (size_t) maxCrossovers; ++j)
        modulationStep[j] = (modulationTarget[j] - modulation[j]) / rampSamples;
    modulationRemaining = rampSamples;
}

void CrossoverNetwork::advanceModulation (int numSamples) noexcept
{
    const auto steps = std::min (numSamples, modulationRemaining);
    modulationRemaining -= steps;
    if (modulationRemaining == 0)
    {
        modulation = modulationTarget;
        // Back at rest: the next update uses the knobs alone, as without modulation.
        modulationActive = std::any_of (modulation.begin(), modulation.end(), [] (double m) { return m > 0.0 || m < 0.0; });
    }
    else
        for (size_t j = 0; j < (size_t) maxCrossovers; ++j)
            modulation[j] += modulationStep[j] * steps;
}

void CrossoverNetwork::setStructure (int bands, const SlopeIndices& slopeIndices) noexcept
{
    numBands = std::clamp (bands, 1, maxBands);
    for (size_t j = 0; j < slopes.size(); ++j)
        slopes[j] = std::clamp (slopeIndices[j], 0, (int) crossoverSlopes.size() - 1);
    reset();
}

bool CrossoverNetwork::isStructureDifferent (int bands, const SlopeIndices& slopeIndices) const noexcept
{
    if (std::clamp (bands, 1, maxBands) != numBands)
        return true;
    for (int j = 0; j < numBands - 1; ++j)
        if (std::clamp (slopeIndices[(size_t) j], 0, (int) crossoverSlopes.size() - 1) != slopes[(size_t) j])
            return true;
    return false;
}

void CrossoverNetwork::setFrequencies (const std::array<double, maxCrossovers>& hz, bool jump) noexcept
{
    const auto top = 0.49 * sampleRate;
    auto changed = false;
    for (size_t j = 0; j < (size_t) maxCrossovers; ++j)
    {
        const auto target = std::log (std::clamp (hz[j], 1.0, top));
        if (target < logTarget[j] || target > logTarget[j])
            changed = true;
        logTarget[j] = target;
    }

    if (jump)
    {
        logFrequency = logTarget;
        glideRemaining = 0;
        updateCoefficients();
        samplesToUpdate = 0;
        return;
    }

    if (changed)
    {
        for (size_t j = 0; j < (size_t) maxCrossovers; ++j)
            logStep[j] = (logTarget[j] - logFrequency[j]) / glideLength;
        glideRemaining = glideLength;
    }
}

double CrossoverNetwork::getCurrentFrequency (int crossover) const noexcept
{
    return std::exp (logFrequency[(size_t) std::clamp (crossover, 0, maxCrossovers - 1)]);
}

double CrossoverNetwork::getAppliedFrequency (int crossover) const noexcept
{
    return std::exp (applied[(size_t) std::clamp (crossover, 0, maxCrossovers - 1)]);
}

void CrossoverNetwork::reset() noexcept
{
    for (auto& c : channels)
        c = {};
}

void CrossoverNetwork::updateCoefficients() noexcept
{
    applied = logFrequency;
    if (modulationActive)
    {
        // Each one inside its room: above the one below as it ends up, below the knob of the
        // one above, 1/3 octave from both (never pushing them).
        const auto spacing = minCrossoverSpacingOctaves * 0.69314718055994530942;
        const auto count = numBands - 1;
        for (int j = 0; j < count; ++j)
        {
            const auto knob = logFrequency[(size_t) j];
            auto low = j == 0 ? lowestLog : applied[(size_t) (j - 1)] + spacing;
            auto high = j == count - 1 ? highestLog : logFrequency[(size_t) (j + 1)] - spacing;
            low = std::min (low, knob);
            high = std::max (high, knob);
            applied[(size_t) j] = std::clamp (knob + modulation[(size_t) j], low, high);
        }
    }

    for (size_t j = 0; j < (size_t) maxCrossovers; ++j)
    {
        const auto g = std::tan (pi * std::exp (applied[j]) / sampleRate);
        auto& c = coefficients[j];
        c.onePole = g / (1.0 + g);
        design (c.butterworth2, g, kButterworth2);
        design (c.butterworth4a, g, kButterworth4a);
        design (c.butterworth4b, g, kButterworth4b);
    }
}

void CrossoverNetwork::advanceGlide (int numSamples) noexcept
{
    const auto steps = std::min (numSamples, glideRemaining);
    glideRemaining -= steps;
    if (glideRemaining == 0)
        logFrequency = logTarget;
    else
        for (size_t j = 0; j < (size_t) maxCrossovers; ++j)
            logFrequency[j] += logStep[j] * steps;
}

void CrossoverNetwork::split (int crossover, State* s, double x, double& low, double& high) const noexcept
{
    const auto& c = coefficients[(size_t) crossover];

    switch (slopes[(size_t) crossover])
    {
        case slope6:
            low = onePoleLowPass (c.onePole, s[0], x);
            high = x - low;
            break;

        case slope12:
        {
            // LR2: two first-order sections. The high band is inverted so the sum is an allpass.
            const auto lp = onePoleLowPass (c.onePole, s[0], x);
            const auto hp = x - lp;
            low = onePoleLowPass (c.onePole, s[1], lp);
            high = -(hp - onePoleLowPass (c.onePole, s[2], hp));
            break;
        }

        case slope24:
        {
            // LR4: the first Butterworth section is shared by both outputs.
            double lp, bp, hp;
            svf (c.butterworth2, s[0], x, lp, bp, hp);
            low = svfLowPass (c.butterworth2, s[1], lp);
            high = svfHighPass (c.butterworth2, s[2], hp);
            break;
        }

        default:
        {
            // LR8: two 4th-order Butterworth filters in series on each side.
            double lp, bp, hp;
            svf (c.butterworth4a, s[0], x, lp, bp, hp);
            lp = svfLowPass (c.butterworth4b, s[1], lp);
            lp = svfLowPass (c.butterworth4a, s[2], lp);
            low = svfLowPass (c.butterworth4b, s[3], lp);
            hp = svfHighPass (c.butterworth4b, s[4], hp);
            hp = svfHighPass (c.butterworth4a, s[5], hp);
            high = svfHighPass (c.butterworth4b, s[6], hp);
            break;
        }
    }
}

double CrossoverNetwork::allpass (int crossover, State* s, double x) const noexcept
{
    const auto& c = coefficients[(size_t) crossover];

    switch (slopes[(size_t) crossover])
    {
        case slope6:
            return x; // the two bands already sum to the input

        case slope12:
            return 2.0 * onePoleLowPass (c.onePole, s[0], x) - x; // LP − HP

        case slope24:
            return svfAllpass (c.butterworth2, s[0], x);

        default:
            return svfAllpass (c.butterworth4b, s[1], svfAllpass (c.butterworth4a, s[0], x));
    }
}

void CrossoverNetwork::process (const float* const* input, int numChannels, float* const* outputs, int numSamples) noexcept
{
    const auto channelCount = std::clamp (numChannels, 0, maxChannels);
    const auto lastCrossover = numBands - 1;

    if (numBands == 1)
    {
        for (int ch = 0; ch < channelCount; ++ch)
            std::copy_n (input[ch], numSamples, outputs[ch]);
        return;
    }

    for (int offset = 0; offset < numSamples;)
    {
        if (samplesToUpdate <= 0)
        {
            const auto gliding = glideRemaining > 0;
            const auto modulated = modulationActive; // also the last update on the way back to rest
            if (gliding)
                advanceGlide (updateInterval);
            if (modulationRemaining > 0)
                advanceModulation (updateInterval);
            if (gliding || modulated)
                updateCoefficients();
            samplesToUpdate = updateInterval;
        }

        const auto length = std::min (numSamples - offset, samplesToUpdate);

        for (int ch = 0; ch < channelCount; ++ch)
        {
            auto& state = channels[(size_t) ch];
            const auto* in = input[ch];

            for (int i = offset; i < offset + length; ++i)
            {
                // Bottom-up: band b is the low output of crossover b; the rest goes on up.
                auto rest = (double) in[i];
                for (int b = 0; b < lastCrossover; ++b)
                {
                    double low, high;
                    split (b, state.split[(size_t) b].data(), rest, low, high);

                    // Phase compensation: the allpass of every crossover above this band.
                    for (int j = b + 1; j < lastCrossover; ++j)
                        low = allpass (j, state.allpass[(size_t) b][(size_t) j].data(), low);

                    outputs[b * maxChannels + ch][i] = (float) low;
                    rest = high;
                }
                outputs[lastCrossover * maxChannels + ch][i] = (float) rest;
            }
        }

        samplesToUpdate -= length;
        offset += length;
    }
}

} // namespace pm::dsp::sat
