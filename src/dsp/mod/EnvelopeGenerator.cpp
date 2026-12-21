// SPDX-License-Identifier: AGPL-3.0-or-later
// Copyright (C) 2026 JoseFrMunoz
// This file is part of P.Melodies. See LICENSE for the full license text.

#include "dsp/mod/EnvelopeGenerator.h"

#include <cmath>

namespace pm::dsp::mod
{

float EnvelopeGenerator::curve (float u, float k) noexcept
{
    u = std::clamp (u, 0.0f, 1.0f);
    if (std::abs (k) < 1.0e-3f)
        return u;
    return std::expm1 (k * u) / std::expm1 (k);
}

float EnvelopeGenerator::inverseCurve (float y, float k) noexcept
{
    y = std::clamp (y, 0.0f, 1.0f);
    if (std::abs (k) < 1.0e-3f)
        return y;
    return std::clamp (std::log1p (y * std::expm1 (k)) / k, 0.0f, 1.0f);
}

void EnvelopeGenerator::prepare (double maxSampleRate)
{
    peaks.prepare ((int) std::ceil (peakWindowMs * 0.001 * maxSampleRate) + 1);
    setSampleRate (maxSampleRate);
}

void EnvelopeGenerator::setSampleRate (double baseRate) noexcept
{
    sampleRate = baseRate;
    peaks.setLength (std::max (1, (int) std::lround (peakWindowMs * 0.001 * sampleRate)));
    sustainGlide = (float) (1.0 - std::exp (-1.0 / (sustainGlideMs * 0.001 * sampleRate)));
    reset();
}

int EnvelopeGenerator::samplesFor (float milliseconds) const noexcept
{
    return std::max (1, (int) std::lround (milliseconds * 0.001 * sampleRate));
}

void EnvelopeGenerator::setSettings (const Settings& newSettings) noexcept
{
    settings = newSettings;

    // A stage in progress takes the new length from where it is.
    switch (stage)
    {
        case Stage::attack:  step = 1.0f / (float) samplesFor (settings.attackMs); break;
        case Stage::decay:   step = 1.0f / (float) samplesFor (settings.decayMs); break;
        case Stage::release: step = 1.0f / (float) samplesFor (settings.releaseMs); break;
        case Stage::idle:
        case Stage::delay:
        case Stage::sustain:
        case Stage::hold:
            break;
    }
}

void EnvelopeGenerator::reset() noexcept
{
    peaks.reset();
    levelDb = floorDb;
    gateOpen = false;
    stage = Stage::idle;
    envelope = 0.0f;
    position = step = 0.0f;
    remaining = 0;
    stageLength = 1;
    releaseFrom = 0.0f;
}

void EnvelopeGenerator::startAttack() noexcept
{
    stage = Stage::attack;
    position = inverseCurve (envelope, maxCurve * settings.attackSlope);
    step = 1.0f / (float) samplesFor (settings.attackMs);
}

void EnvelopeGenerator::startRelease() noexcept
{
    stage = Stage::release;
    releaseFrom = envelope;
    position = 0.0f;
    step = 1.0f / (float) samplesFor (settings.releaseMs);
}

float EnvelopeGenerator::process (float peak) noexcept
{
    levelDb = toDb (peaks.push (peak));

    // Gate with hysteresis.
    if (! gateOpen && levelDb > settings.thresholdDb)
    {
        gateOpen = true;
        if (settings.delayMs > 0.0f)
        {
            stage = Stage::delay;
            remaining = stageLength = samplesFor (settings.delayMs);
        }
        else
        {
            startAttack();
        }
    }
    else if (gateOpen && levelDb < settings.thresholdDb - hysteresisDb)
    {
        gateOpen = false;
        if (stage == Stage::delay || stage == Stage::attack || stage == Stage::decay || stage == Stage::sustain)
        {
            if (settings.holdMs > 0.0f)
            {
                stage = Stage::hold;
                remaining = stageLength = samplesFor (settings.holdMs);
            }
            else
            {
                startRelease();
            }
        }
    }

    switch (stage)
    {
        case Stage::idle:
            envelope = 0.0f;
            break;

        case Stage::delay:
            // The value stays where it was (0, or where a retrigger caught it).
            if (--remaining <= 0)
                startAttack();
            break;

        case Stage::attack:
            position = std::min (1.0f, position + step);
            envelope = curve (position, maxCurve * settings.attackSlope);
            if (position >= 1.0f)
            {
                stage = Stage::decay;
                position = 0.0f;
                step = 1.0f / (float) samplesFor (settings.decayMs);
            }
            break;

        case Stage::decay:
            position = std::min (1.0f, position + step);
            envelope = 1.0f - (1.0f - settings.sustain) * curve (position, maxCurve * settings.decaySlope);
            if (position >= 1.0f)
                stage = Stage::sustain;
            break;

        case Stage::sustain:
            envelope += sustainGlide * (settings.sustain - envelope);
            break;

        case Stage::hold:
            if (--remaining <= 0)
                startRelease();
            break;

        case Stage::release:
            position = std::min (1.0f, position + step);
            envelope = releaseFrom * (1.0f - curve (position, maxCurve * settings.releaseSlope));
            if (position >= 1.0f)
            {
                stage = Stage::idle;
                envelope = 0.0f;
            }
            break;
    }

    return getOutput();
}

float EnvelopeGenerator::getStageProgress() const noexcept
{
    switch (stage)
    {
        case Stage::attack:
        case Stage::decay:
        case Stage::release:
            return position;
        case Stage::delay:
        case Stage::hold:
            return 1.0f - (float) remaining / (float) std::max (1, stageLength);
        case Stage::idle:
        case Stage::sustain:
            break;
    }
    return 0.0f;
}

void EnvelopeGenerator::copyStateFrom (const EnvelopeGenerator& other) noexcept
{
    peaks.copyFrom (other.peaks);
    settings = other.settings;
    levelDb = other.levelDb;
    gateOpen = other.gateOpen;
    stage = other.stage;
    envelope = other.envelope;
    position = other.position;
    step = other.step;
    remaining = other.remaining;
    stageLength = other.stageLength;
    releaseFrom = other.releaseFrom;
}

} // namespace pm::dsp::mod
