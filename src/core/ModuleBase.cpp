// SPDX-License-Identifier: AGPL-3.0-or-later
// Copyright (C) 2026 JoseFrMunoz
// This file is part of P.Melodies. See LICENSE for the full license text.

#include "core/ModuleBase.h"

#include "core/DebugChecks.h"

namespace pm
{

ModuleBase::ModuleBase (ModuleId moduleId, bool moduleUsesOversampling, bool moduleUsesSidechain) noexcept
    : id (moduleId), usesOversampling (moduleUsesOversampling), usesSidechain (moduleUsesSidechain)
{
}

void ModuleBase::prepare (const juce::dsp::ProcessSpec& spec)
{
    jassert (spec.sampleRate > 0.0 && spec.maximumBlockSize > 0 && spec.numChannels > 0);

    baseSampleRate = spec.sampleRate;
    maxBlockSize = (int) spec.maximumBlockSize;
    const auto numChannels = (int) spec.numChannels;

    prepareCore (baseSampleRate, maxBlockSize, numChannels);

    maxOversamplingLatency = 0;

    if (usesOversampling)
    {
        oversampling.prepare (numChannels, maxBlockSize);
        maxOversamplingLatency = oversampling.getMaxLatencySamples();

        if (usesSidechain)
            sidechainOversampling.prepare (maxSidechainChannels, maxBlockSize);
    }

    totalLatency = getCoreLatencySamples() + maxOversamplingLatency;
    preRollSamples = totalLatency + maxOversamplingLatency + getCoreSettleSamples();
    gainStep = (float) (1.0 / juce::jmax (1.0, fadeSeconds * baseSampleRate));
    standbyStep = (float) (1.0 / juce::jmax (1.0, standbyFadeSeconds * baseSampleRate));
    riseStep = gainStep;

    dryBuffer.setSize (numChannels, maxBlockSize, false, true, false);
    dryDelay.prepare (numChannels, totalLatency);
    dryDelay.setDelay (totalLatency);
    wetPadding.prepare (numChannels, maxOversamplingLatency);

    activeOversamplingIndex = desiredOversamplingIndex();
    applyOversamplingIndex (activeOversamplingIndex);

    reset();
}

void ModuleBase::reset()
{
    dryDelay.reset();
    wetPadding.reset();

    if (usesOversampling)
    {
        oversampling.reset();
        sidechainOversampling.reset();
    }

    resetCore();

    stage = Stage::disengaged;
    gain = 0.0f;
    riseStep = gainStep;
    preRollRemaining = 0;
    coreIdle = false;
}

void ModuleBase::setMinimumOversamplingIndex (int index) noexcept
{
    minimumOversamplingIndex = juce::jlimit (0, dsp::OversamplingEngine::maxFactorIndex, index);
}

int ModuleBase::desiredOversamplingIndex() const noexcept
{
    if (! usesOversampling)
        return 0;

    return juce::jlimit (0, dsp::OversamplingEngine::maxFactorIndex,
                         juce::jmax (getRequestedOversamplingIndex(), minimumOversamplingIndex));
}

void ModuleBase::applyOversamplingIndex (int index) noexcept
{
    activeOversamplingIndex = index;
    const auto pathLatency = usesOversampling ? oversampling.getLatencySamples (index) : 0;
    wetPadding.setDelay (maxOversamplingLatency - pathLatency);
    setCoreSampleRate (baseSampleRate * dsp::OversamplingEngine::factorForIndex (index));
}

void ModuleBase::updateStageAtBlockStart() noexcept
{
    const auto desiredIndex = desiredOversamplingIndex();
    const auto needsFactorChange = desiredIndex != activeOversamplingIndex;
    const auto shouldRun = ! bypassed && ! isCoreNeutral();
    const auto wantsWet = shouldRun && ! needsFactorChange && ! needsCoreRestart();
    coreIdle = wantsWet && isCoreIdle();

    switch (stage)
    {
        case Stage::engaged:
        case Stage::fadingIn:
            if (! wantsWet)
                stage = Stage::fadingOut;
            else if (coreIdle)
                stage = Stage::fadingToStandby;
            break;

        case Stage::fadingOut:
            if (wantsWet)
            {
                stage = coreIdle ? Stage::fadingToStandby : Stage::fadingIn;
                riseStep = gainStep;
            }
            break;

        case Stage::fadingToStandby:
            if (! wantsWet)
                stage = Stage::fadingOut;
            else if (! coreIdle)
                leaveStandby();
            break;

        case Stage::standby:
            if (! wantsWet)
            {
                stage = Stage::disengaged;
                gain = 0.0f;
            }
            else if (! coreIdle)
            {
                leaveStandby();
            }
            break;

        case Stage::preRoll:
            if (! wantsWet)
            {
                stage = Stage::disengaged;
                gain = 0.0f;
            }
            break;

        case Stage::disengaged:
            break;
    }

    if (stage == Stage::disengaged)
    {
        if (needsFactorChange)
            applyOversamplingIndex (desiredIndex);

        if (shouldRun)
        {
            resetCore();

            if (usesOversampling)
            {
                oversampling.reset();
                sidechainOversampling.reset();
            }

            wetPadding.reset();
            stage = Stage::preRoll;
            preRollRemaining = preRollSamples;
            gain = 0.0f;
            coreIdle = isCoreIdle(); // after the reset and a factor change (asked before, it said no)
        }
    }
}

void ModuleBase::leaveStandby() noexcept
{
    stage = Stage::fadingIn;
    riseStep = standbyStep;
}

float ModuleBase::nextGain() noexcept
{
    switch (stage)
    {
        case Stage::preRoll:
            if (preRollRemaining > 0)
            {
                --preRollRemaining;
                return 0.0f;
            }
            if (coreIdle)
            {
                stage = Stage::standby;
                return 0.0f;
            }
            stage = Stage::fadingIn;
            riseStep = gainStep;
            [[fallthrough]];

        case Stage::fadingIn:
            gain += riseStep;
            if (gain >= 1.0f)
            {
                gain = 1.0f;
                stage = Stage::engaged;
            }
            return gain;

        case Stage::fadingOut:
        case Stage::fadingToStandby:
            gain -= gainStep;
            if (gain <= 0.0f)
            {
                gain = 0.0f;
                stage = stage == Stage::fadingOut ? Stage::disengaged : Stage::standby;
            }
            return gain;

        case Stage::engaged:
            return 1.0f;

        case Stage::standby:
        case Stage::disengaged:
            break;
    }

    return 0.0f;
}

void ModuleBase::process (juce::dsp::AudioBlock<float> block, const SidechainBlock* sidechain) noexcept
{
    const auto numSamples = block.getNumSamples();
    const auto numChannels = juce::jmin (block.getNumChannels(), (size_t) dryBuffer.getNumChannels());

    jassert ((int) numSamples <= maxBlockSize);

    if (numSamples == 0 || numChannels == 0)
        return;

    block = block.getSubsetChannelBlock (0, numChannels);

    const auto tap = analyzerListening ? analyzerTap : nullptr;
    if (tap != nullptr)
        tap->push (block, dsp::AnalyzerTap::Point::pre);

    // 1. Latency-aligned dry path (read before the block is overwritten).
    auto dry = juce::dsp::AudioBlock<float> (dryBuffer).getSubsetChannelBlock (0, numChannels).getSubBlock (0, numSamples);
    dryDelay.process (juce::dsp::AudioBlock<const float> (block), dry);

    // 2. Decide what the wet path does during this block.
    updateStageAtBlockStart();

    const auto finish = [&] (bool wetHeard)
    {
        if (tap != nullptr)
            tap->push (block, dsp::AnalyzerTap::Point::post);
        if (analyzerListening)
            observe (dry, block, sidechain, wetHeard);
    };

    if (stage == Stage::disengaged)
    {
        block.copyFrom (dry);
        finish (false);
        return;
    }

    // 3. Wet path, in place. A module that reads the sidechain gets it at the same rate.
    const auto factorIndex = usesOversampling ? activeOversamplingIndex : 0;
    const auto wantsSidechainNow = usesSidechain && wantsSidechain();
    if (wantsSidechainNow && ! sidechainWanted && usesOversampling)
        sidechainOversampling.reset();
    sidechainWanted = wantsSidechainNow;
    const SidechainBlock* coreSidechain = wantsSidechainNow ? sidechain : nullptr;
    SidechainBlock upsampledSidechain;

    if (coreSidechain != nullptr && factorIndex > 0)
    {
        const auto channels = juce::jmin (coreSidechain->getNumChannels(), (size_t) maxSidechainChannels);
        if (channels > 0 && coreSidechain->getNumSamples() >= numSamples)
        {
            upsampledSidechain = sidechainOversampling.upsample (
                factorIndex, coreSidechain->getSubsetChannelBlock (0, channels).getSubBlock (0, numSamples));
            coreSidechain = &upsampledSidechain;
        }
        else
        {
            coreSidechain = nullptr;
        }
    }

    oversampling.process (factorIndex, block,
                          [this, coreSidechain] (juce::dsp::AudioBlock<float> highRate) { processCore (highRate, coreSidechain); });
    wetPadding.process (block);

    debug::checkFinite (block, "module wet path");

    // 4. A core on standby that saw an event coming in this block: the wet path fades in from the
    //    start of the block, before the event reaches the output.
    if (stage == Stage::preRoll)
        coreIdle = coreIdle && isCoreIdle(); // the pre-roll may end in this block
    else if ((stage == Stage::standby || stage == Stage::fadingToStandby) && ! isCoreIdle())
        leaveStandby();

    if (stage == Stage::standby)
    {
        block.copyFrom (dry);
        finish (false);
        return;
    }

    // 5. Fade between dry and wet.
    if (stage == Stage::engaged)
    {
        finish (true);
        return;
    }

    for (size_t i = 0; i < numSamples; ++i)
    {
        const auto g = nextGain();

        for (size_t ch = 0; ch < numChannels; ++ch)
        {
            auto* out = block.getChannelPointer (ch);
            const auto d = dry.getSample ((int) ch, (int) i);

            if (g <= 0.0f)
                out[i] = d;
            else if (g < 1.0f)
                out[i] = d + g * (out[i] - d);
        }
    }

    finish (true);
}

void ModuleBase::copyStateFrom (const ModuleBase& other) noexcept
{
    jassert (other.id == id && other.totalLatency == totalLatency);

    if (other.id != id || other.totalLatency != totalLatency)
        return;

    dryDelay.copyStateFrom (other.dryDelay);

    if (other.activeOversamplingIndex != activeOversamplingIndex)
        applyOversamplingIndex (other.activeOversamplingIndex);

    wetPadding.copyStateFrom (other.wetPadding);

    if (usesOversampling)
    {
        oversampling.reset();
        sidechainOversampling.reset();
    }

    bypassed = other.bypassed;
    minimumOversamplingIndex = other.minimumOversamplingIndex;
    stage = other.stage;
    gain = other.gain;
    riseStep = other.riseStep;
    preRollRemaining = other.preRollRemaining;
    coreIdle = other.coreIdle;

    copyCoreStateFrom (other);
}

} // namespace pm
