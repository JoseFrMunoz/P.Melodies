// SPDX-License-Identifier: AGPL-3.0-or-later
// Copyright (C) 2026 JoseFrMunoz
// This file is part of P.Melodies. See LICENSE for the full license text.

#include "modules/sat/SaturationBand.h"

#include <cmath>

namespace pm::sat
{

namespace
{
constexpr double pi = 3.14159265358979323846;

float clampFeedbackHz (float hz, double sampleRate) noexcept
{
    return juce::jlimit (minFeedbackHz, juce::jmin (maxFeedbackHz, (float) (0.45 * sampleRate)), hz);
}

constexpr float dbToNepers = 0.11512925464970229f; // ln (10) / 20

float dbToGain (float db) noexcept { return std::exp (db * dbToNepers); }

constexpr int toneTarget (size_t tone) noexcept { return (int) mod::BandTarget::low + (int) tone; }
} // namespace

dsp::eq::FilterType SaturationBand::toneType (int index) noexcept
{
    switch (index)
    {
        case 0:  return dsp::eq::FilterType::lowShelf;
        case 2:  return dsp::eq::FilterType::highShelf;
        default: return dsp::eq::FilterType::bell;
    }
}

float SaturationBand::knobSpan (mod::BandTarget target) noexcept
{
    switch (target)
    {
        case mod::BandTarget::drive:             return maxDriveDb;
        case mod::BandTarget::mix:               return 1.0f;
        case mod::BandTarget::feedback:          return 1.0f;
        case mod::BandTarget::feedbackFrequency: return std::log (maxFeedbackHz / minFeedbackHz);
        case mod::BandTarget::dynamics:          return 2.0f;
        case mod::BandTarget::low:
        case mod::BandTarget::mid:
        case mod::BandTarget::high:
        case mod::BandTarget::presence:          return 2.0f * maxToneDb;
        case mod::BandTarget::level:             return 2.0f * maxLevelDb;
    }
    return 1.0f;
}

void SaturationBand::setToneTables (const ToneTables* tables, int factorIndex) noexcept
{
    toneTables = tables;
    toneFactorIndex = factorIndex;
}

void SaturationBand::setModulation (const std::array<bool, mod::numBandTargets>& modulatedKnobs,
                                    const std::array<float, mod::numBandTargets>& endOffsets, int numSamples) noexcept
{
    const auto length = juce::jmax (1, numSamples);
    auto any = false;
    for (size_t t = 0; t < (size_t) mod::numBandTargets; ++t)
    {
        const auto end = modulatedKnobs[t] && std::isfinite (endOffsets[t]) ? endOffsets[t] : 0.0f;
        const auto moving = modulatedKnobs[t] || end > 0.0f || end < 0.0f || modOffset[t] > 0.0f || modOffset[t] < 0.0f;
        targetModulated[t] = moving;
        modActive[t] = modulatedKnobs[t];
        modEnd[t] = end;
        modStep[t] = moving ? (end - modOffset[t]) / (float) length : 0.0f;
        any = any || moving;
    }
    modRemaining = length;
    modulated = any;
}

void SaturationBand::prepare (double newSampleRate) noexcept
{
    sampleRate = newSampleRate;
    glideLength = juce::jmax (1, juce::roundToInt (glideSeconds * sampleRate));
    styleFadeStep = (float) (1.0 / (styleFadeSeconds * sampleRate));
    attackCoefficient = (float) (1.0 - std::exp (-1.0 / (attackSeconds * sampleRate)));
    releaseCoefficient = (float) (1.0 - std::exp (-1.0 / (releaseSeconds * sampleRate)));
    gateOpenStep = (float) (1.0 / (gateOpenSeconds * sampleRate));
    gateCloseStep = (float) (1.0 / (gateCloseSeconds * sampleRate));

    for (auto* s : { &drive, &mix, &feedback, &dynamics, &levelDb, &active })
        s->reset (sampleRate, glideSeconds);
    for (auto& t : tone)
        t.reset (sampleRate, glideSeconds);

    for (auto& shaper : shapers)
        shaper.prepare (sampleRate);

    reset();
}

void SaturationBand::reset() noexcept
{
    drive.setCurrentAndTargetValue (target.driveDb);
    mix.setCurrentAndTargetValue (target.mix);
    feedback.setCurrentAndTargetValue (target.feedback);
    dynamics.setCurrentAndTargetValue (target.dynamics);
    levelDb.setCurrentAndTargetValue (target.levelDb);
    active.setCurrentAndTargetValue (target.bypassed ? 0.0f : 1.0f);
    for (size_t t = 0; t < tone.size(); ++t)
        tone[t].setCurrentAndTargetValue (target.toneDb[t]);

    logFeedbackHz = logFeedbackTarget = std::log (clampFeedbackHz (target.feedbackHz, sampleRate));
    feedbackGlideRemaining = 0;

    activeShaper = 0;
    shapers[0].setStyle (target.style);
    styleFade = 1.0f;

    modOffset = modStep = modEnd = {};
    targetModulated = modActive = {};
    modRemaining = 0;
    modulated = false;
    feedbackFromModulation = false;

    clearState();
    skipping = target.isNeutral();
}

void SaturationBand::clearState() noexcept
{
    for (auto& shaper : shapers)
        shaper.reset();
    for (auto& f : toneFilters)
    {
        f.cascade.reset();
        f.active = false;
        f.fromTable = false;
        f.appliedDb = 0.0f;
    }
    fbS1.fill (0.0f);
    fbS2.fill (0.0f);
    previousOutput.fill (0.0f);
    gate = 0.0f;
    envelope = 0.0f;
    effectiveDriveDb = drive.getCurrentValue();
    controlValid = false;
    samplesToUpdate = 0;
    updateFeedbackFilter();
    updateBlockRate (0);
}

void SaturationBand::setTarget (const BandParameters& parameters) noexcept
{
    auto next = parameters;
    next.driveDb = juce::jlimit (0.0f, maxDriveDb, next.driveDb);
    next.mix = juce::jlimit (0.0f, 1.0f, next.mix);
    next.feedback = juce::jlimit (0.0f, 1.0f, next.feedback);
    next.dynamics = juce::jlimit (-1.0f, 1.0f, next.dynamics);
    next.levelDb = juce::jlimit (-maxLevelDb, maxLevelDb, next.levelDb);
    for (auto& t : next.toneDb)
        t = juce::jlimit (-maxToneDb, maxToneDb, t);

    const auto styleChanged = next.style != target.style;
    target = next;
    controlValid = false;

    if (skipping)
    {
        // Nothing to glide from: start at the targets.
        reset();
        return;
    }

    drive.setTargetValue (target.driveDb);
    mix.setTargetValue (target.mix);
    feedback.setTargetValue (target.feedback);
    dynamics.setTargetValue (target.dynamics);
    levelDb.setTargetValue (target.levelDb);
    active.setTargetValue (target.bypassed ? 0.0f : 1.0f);
    for (size_t t = 0; t < tone.size(); ++t)
        tone[t].setTargetValue (target.toneDb[t]);

    const auto logTarget = std::log (clampFeedbackHz (target.feedbackHz, sampleRate));
    if (logTarget > logFeedbackTarget || logTarget < logFeedbackTarget)
    {
        logFeedbackTarget = logTarget;
        logFeedbackStep = (logFeedbackTarget - logFeedbackHz) / (float) glideLength;
        feedbackGlideRemaining = glideLength;
    }

    if (styleChanged)
    {
        // The new style starts from rest and fades in over the old one.
        activeShaper = 1 - activeShaper;
        auto& shaper = shapers[(size_t) activeShaper];
        shaper.setStyle (target.style);
        shaper.setColourDepth (dsp::sat::colourDepth (drive.getCurrentValue()), 0);
        styleFade = 0.0f;
    }
}

bool SaturationBand::isSettled() const noexcept
{
    if (drive.isSmoothing() || mix.isSmoothing() || feedback.isSmoothing() || dynamics.isSmoothing()
        || levelDb.isSmoothing() || active.isSmoothing() || styleFade < 1.0f)
        return false;
    for (const auto& t : tone)
        if (t.isSmoothing())
            return false;
    return true;
}

float SaturationBand::compensation (int shaper, float driveDb) const noexcept
{
    return dsp::sat::CompensationTable::get().gain (shapers[(size_t) shaper].getStyle(), driveDb);
}

void SaturationBand::updateFeedbackFilter() noexcept
{
    updateFeedbackFilter (logFeedbackHz);
}

void SaturationBand::updateFeedbackFilter (float logHz) noexcept
{
    const auto g = (float) std::tan (pi * std::exp ((double) logHz) / sampleRate);
    fbA1 = 1.0f / (1.0f + g * (g + fbK));
    fbA2 = g * fbA1;
    fbA3 = g * fbA2;
}

void SaturationBand::updateBlockRate (int rampSamples) noexcept
{
    const auto depth = dsp::sat::colourDepth (drive.getCurrentValue());
    shapers[(size_t) activeShaper].setColourDepth (depth, rampSamples);
    if (styleFade < 1.0f)
        shapers[(size_t) (1 - activeShaper)].setColourDepth (depth, rampSamples);

    for (size_t t = 0; t < toneFilters.size(); ++t)
    {
        auto& f = toneFilters[t];

        if (targetModulated[(size_t) toneTarget (t)] && toneTables != nullptr)
        {
            // Modulated: from the tables, always running (0 dB is the identity) so it never
            // switches on and off while it moves.
            const auto gainDb = juce::jlimit (-maxToneDb, maxToneDb,
                                              tone[t].getCurrentValue()
                                                  + modOffset[(size_t) toneTarget (t)] * knobSpan ((mod::BandTarget) toneTarget (t)));
            if (! f.active)
                f.cascade.reset();
            f.cascade.setCoefficients (toneTables->lookup (toneFactorIndex, (int) t, gainDb), f.active ? rampSamples : 0);
            f.appliedDb = gainDb;
            f.active = true;
            f.fromTable = true;
            continue;
        }

        const auto gainDb = tone[t].getCurrentValue();
        if (std::abs (gainDb) < 0.005f)
        {
            f.active = false;
            f.fromTable = false;
            continue;
        }
        if (f.active && ! f.fromTable && ! (std::abs (gainDb - f.appliedDb) > 1.0e-4f))
            continue;

        dsp::eq::BandSettings settings;
        settings.type = toneType ((int) t);
        settings.frequency = toneHz[t];
        settings.gainDb = gainDb;
        settings.q = toneQ[t];
        if (! f.active)
            f.cascade.reset();
        f.cascade.setCoefficients (dsp::eq::designBand (settings, sampleRate), f.active ? rampSamples : 0);
        f.appliedDb = gainDb;
        f.active = true;
        f.fromTable = false;
    }
}

void SaturationBand::process (float* const* channels, int numChannels, int numSamples) noexcept
{
    using T = mod::BandTarget;

    if (skipping)
    {
        if (target.isNeutral() && ! modulated)
            return;
        skipping = false; // reset() already left everything at rest, at the targets
    }

    const auto channelCount = juce::jmin (numChannels, maxChannels);
    const auto& table = dsp::sat::CompensationTable::get();
    const auto wasFading = styleFade < 1.0f;

    for (int offset = 0; offset < numSamples;)
    {
        if (samplesToUpdate <= 0)
        {
            if (feedbackGlideRemaining > 0)
            {
                const auto steps = juce::jmin (updateInterval, feedbackGlideRemaining);
                feedbackGlideRemaining -= steps;
                logFeedbackHz = feedbackGlideRemaining == 0 ? logFeedbackTarget : logFeedbackHz + logFeedbackStep * (float) steps;
                updateFeedbackFilter();
            }
            if (isTargetModulated (T::feedbackFrequency))
            {
                const auto lowest = std::log (minFeedbackHz);
                const auto highest = std::log (clampFeedbackHz (maxFeedbackHz, sampleRate));
                updateFeedbackFilter (juce::jlimit (lowest, highest,
                                                    logFeedbackHz + modOffset[(size_t) T::feedbackFrequency] * knobSpan (T::feedbackFrequency)));
                feedbackFromModulation = true;
            }
            else if (feedbackFromModulation)
            {
                updateFeedbackFilter(); // back to the knob exactly
                feedbackFromModulation = false;
            }
            updateBlockRate (updateInterval);
            samplesToUpdate = updateInterval;
        }

        const auto length = juce::jmin (numSamples - offset, samplesToUpdate);
        const auto fading = styleFade < 1.0f;
        const auto driveMoving = drive.isSmoothing();
        const auto dynamicsOn = dynamics.isSmoothing() || dynamics.getTargetValue() > 0.0f || dynamics.getTargetValue() < 0.0f
                                || isTargetModulated (T::dynamics);
        const auto driveModulated = isTargetModulated (T::drive);
        const auto steadyLevel = dbToGain (levelDb.getTargetValue());
        const auto& activeTraits = shapers[(size_t) activeShaper].getTraits();
        const auto& otherTraits = shapers[(size_t) (1 - activeShaper)].getTraits();

        for (int i = offset; i < offset + length; ++i)
        {
            // Modulation offsets for this sample (linear over the call).
            if (modRemaining > 0)
            {
                if (--modRemaining == 0)
                    modOffset = modEnd;
                else
                    for (size_t t = 0; t < modOffset.size(); ++t)
                        modOffset[t] += modStep[t];
            }

            std::array<float, maxChannels> x {}, y {}, old {};
            auto peak = 0.0f;
            for (int ch = 0; ch < channelCount; ++ch)
            {
                x[(size_t) ch] = channels[ch][i];
                peak = juce::jmax (peak, std::abs (x[(size_t) ch]));
            }

            envelope += (peak > envelope ? attackCoefficient : releaseCoefficient) * (peak - envelope);

            // Drive, moved by the dynamics and the modulation: recomputed while the knob glides,
            // every few samples while the dynamics or a modulation act, and otherwise kept.
            const auto knob = drive.getNextValue();
            auto amountOfDynamics = dynamics.getNextValue();
            if (modulated && isTargetModulated (T::dynamics))
                amountOfDynamics = juce::jlimit (-1.0f, 1.0f, amountOfDynamics + modOffset[(size_t) T::dynamics] * knobSpan (T::dynamics));
            if (! controlValid || driveMoving || ((dynamicsOn || driveModulated) && --controlCountdown <= 0))
            {
                auto driveDb = knob;
                if (driveModulated)
                    driveDb = juce::jlimit (0.0f, maxDriveDb, knob + modOffset[(size_t) T::drive] * knobSpan (T::drive));
                if (amountOfDynamics > 0.0f || amountOfDynamics < 0.0f)
                {
                    const auto levelInDb = 20.0f * std::log10 (juce::jmax (envelope, 1.0e-6f));
                    const auto offsetDb = juce::jlimit (-maxDynamicsOffsetDb, maxDynamicsOffsetDb,
                                                        amountOfDynamics * dynamicsDbPerDb * (levelInDb - dynamicsReferenceDb));
                    driveDb = juce::jlimit (0.0f, dsp::sat::CompensationTable::maxDriveDb, driveDb + offsetDb);
                }
                effectiveDriveDb = driveDb;
                driveGain = std::exp (driveDb * dbToNepers) - 1.0f;
                // The level compensation follows the knob, as with the Dynamics (§12, answer 1).
                activeCompensation = table.gain (shapers[(size_t) activeShaper].getStyle(), knob);
                otherCompensation = table.gain (shapers[(size_t) (1 - activeShaper)].getStyle(), knob);
                controlCountdown = controlInterval;
                controlValid = true;
            }

            // Feedback, gated by the band input.
            auto fbAmount = feedback.getNextValue();
            if (modulated && isTargetModulated (T::feedback))
                fbAmount = juce::jlimit (0.0f, 1.0f, fbAmount + modOffset[(size_t) T::feedback]);
            gate = envelope > gateThreshold ? juce::jmin (1.0f, gate + gateOpenStep) : juce::jmax (0.0f, gate - gateCloseStep);
            const auto loopGain = fbAmount * feedbackMaxLoopGain * gate;
            if (loopGain > 0.0f || fbAmount > 0.0f)
            {
                for (int ch = 0; ch < channelCount; ++ch)
                {
                    const auto c = (size_t) ch;
                    const auto v3 = previousOutput[c] - fbS2[c];
                    const auto v1 = fbA1 * fbS1[c] + fbA2 * v3;
                    const auto v2 = fbS2[c] + fbA2 * fbS1[c] + fbA3 * v3;
                    fbS1[c] = 2.0f * v1 - fbS1[c];
                    fbS2[c] = 2.0f * v2 - fbS2[c];
                    const auto resonance = fbK * v1; // band-pass with a peak gain of 1
                    y[c] = x[c] + loopGain * feedbackLimit * dsp::sat::fastTanh (resonance / feedbackLimit);
                }
            }
            else
            {
                y = x;
            }

            // Style (and the old one while a style change fades).
            if (fading)
                old = y;
            shapers[(size_t) activeShaper].processFrame (y.data(), channelCount, driveGain * activeTraits.hardness, activeCompensation);
            if (fading)
            {
                shapers[(size_t) (1 - activeShaper)].processFrame (old.data(), channelCount, driveGain * otherTraits.hardness,
                                                                   otherCompensation);
                styleFade = juce::jmin (1.0f, styleFade + styleFadeStep);
                for (int ch = 0; ch < channelCount; ++ch)
                    y[(size_t) ch] = old[(size_t) ch] + styleFade * (y[(size_t) ch] - old[(size_t) ch]);
            }
            previousOutput = y;

            for (auto& f : toneFilters)
                if (f.active)
                    f.cascade.processFrame (y.data(), channelCount);

            auto m = mix.getNextValue();
            float level;
            if (modulated && (isTargetModulated (T::mix) || isTargetModulated (T::level)))
            {
                if (isTargetModulated (T::mix))
                    m = juce::jlimit (0.0f, 1.0f, m + modOffset[(size_t) T::mix]);
                const auto knobLevel = levelDb.isSmoothing() ? levelDb.getNextValue() : levelDb.getTargetValue();
                level = isTargetModulated (T::level)
                            ? dbToGain (juce::jlimit (-maxLevelDb, maxLevelDb, knobLevel + modOffset[(size_t) T::level] * knobSpan (T::level)))
                            : dbToGain (knobLevel);
            }
            else
            {
                level = levelDb.isSmoothing() ? dbToGain (levelDb.getNextValue()) : steadyLevel;
            }
            const auto on = active.getNextValue();
            for (int ch = 0; ch < channelCount; ++ch)
            {
                const auto c = (size_t) ch;
                const auto out = level * (x[c] + m * (y[c] - x[c]));
                channels[ch][i] = x[c] + on * (out - x[c]);
            }
        }

        // Keep the tone smoothers moving at the block rate (their values are read above).
        for (auto& t : tone)
            t.skip (length);

        samplesToUpdate -= length;
        offset += length;
    }

    if (wasFading && ! (styleFade < 1.0f))
        shapers[(size_t) (1 - activeShaper)].reset();

    // Modulation back at rest: the band can be neutral again.
    if (modulated && modRemaining == 0)
    {
        auto any = false;
        for (size_t t = 0; t < modOffset.size(); ++t)
        {
            targetModulated[t] = targetModulated[t] && (modOffset[t] > 0.0f || modOffset[t] < 0.0f || modActive[t]);
            any = any || targetModulated[t];
        }
        modulated = any;
    }

    if (isNeutral())
    {
        clearState();
        skipping = true;
    }
}

} // namespace pm::sat
