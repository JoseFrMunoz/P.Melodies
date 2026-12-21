// SPDX-License-Identifier: AGPL-3.0-or-later
// Copyright (C) 2026 JoseFrMunoz
// This file is part of P.Melodies. See LICENSE for the full license text.

#include "dsp/mod/EnvelopeFollower.h"

#include <cmath>

namespace pm::dsp::mod
{

float toDb (float amplitude) noexcept
{
    return amplitude > 1.0e-5f ? 20.0f * std::log10 (amplitude) : floorDb;
}

void EnvelopeFollower::prepare (double maxSampleRate)
{
    peaks.prepare ((int) std::ceil (peakWindowMs * 0.001 * maxSampleRate) + 1);
    setSampleRate (maxSampleRate);
}

void EnvelopeFollower::setSampleRate (double baseRate) noexcept
{
    sampleRate = baseRate;
    peaks.setLength (std::max (1, (int) std::lround (peakWindowMs * 0.001 * sampleRate)));
    fastUp = coefficient (fastAttackMs);
    fastDown = coefficient (fastReleaseMs);
    slowUp = coefficient (slowAttackMs);
    slowDown = coefficient (slowReleaseMs);
    updateCoefficients();
    reset();
}

float EnvelopeFollower::coefficient (double milliseconds) const noexcept
{
    // One-pole smoother covering 63 % of a step in `milliseconds`.
    return (float) (1.0 - std::exp (-1.0 / (std::max (milliseconds, 0.001) * 0.001 * sampleRate)));
}

void EnvelopeFollower::updateCoefficients() noexcept
{
    attack = coefficient (settings.attackMs);
    release = coefficient (settings.releaseMs);
}

void EnvelopeFollower::setSettings (const Settings& newSettings) noexcept
{
    const auto differs = [] (float a, float b) { return a > b || a < b; };
    const auto timesChanged = differs (newSettings.attackMs, settings.attackMs) || differs (newSettings.releaseMs, settings.releaseMs);
    settings = newSettings;
    if (timesChanged)
        updateCoefficients();
}

void EnvelopeFollower::reset() noexcept
{
    peaks.reset();
    levelDb = envelopeDb = floorDb;
    fast = slow = transientOutput = 0.0f;
    output = 0.0f;
}

float EnvelopeFollower::process (float peak) noexcept
{
    levelDb = toDb (peaks.push (peak));

    // Both detectors always run, so switching the mode continues from where the other one is.
    envelopeDb += (levelDb > envelopeDb ? attack : release) * (levelDb - envelopeDb);

    const auto level = unitFromDb (levelDb);
    fast += (level > fast ? fastUp : fastDown) * (level - fast);
    slow += (level > slow ? slowUp : slowDown) * (level - slow);
    const auto transient = std::max (0.0f, fast - slow);
    transientOutput += (transient > transientOutput ? attack : release) * (transient - transientOutput);

    output = settings.transient ? transientOutput : unitFromDb (envelopeDb);
    return output;
}

void EnvelopeFollower::copyStateFrom (const EnvelopeFollower& other) noexcept
{
    peaks.copyFrom (other.peaks);
    settings = other.settings;
    attack = other.attack;
    release = other.release;
    levelDb = other.levelDb;
    envelopeDb = other.envelopeDb;
    fast = other.fast;
    slow = other.slow;
    transientOutput = other.transientOutput;
    output = other.output;
}

} // namespace pm::dsp::mod
