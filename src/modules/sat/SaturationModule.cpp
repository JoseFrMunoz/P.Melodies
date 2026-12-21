// SPDX-License-Identifier: AGPL-3.0-or-later
// Copyright (C) 2026 JoseFrMunoz
// This file is part of P.Melodies. See LICENSE for the full license text.

#include "modules/sat/SaturationModule.h"

#include "core/ModuleParameters.h"

#include <cmath>

namespace pm::sat
{

namespace
{
/** Octaves of the crossover knob (20 Hz … 20 kHz): its 0–1 scale in octaves. */
const double crossoverKnobOctaves = std::log2 (dsp::sat::maxCrossoverHz / dsp::sat::minCrossoverHz);

float unitOfKnob (const BandParameters& band, mod::BandTarget target) noexcept
{
    using T = mod::BandTarget;
    switch (target)
    {
        case T::drive:             return band.driveDb / maxDriveDb;
        case T::mix:               return band.mix;
        case T::feedback:          return band.feedback;
        case T::feedbackFrequency: return std::log (juce::jmax (minFeedbackHz, band.feedbackHz) / minFeedbackHz) / std::log (maxFeedbackHz / minFeedbackHz);
        case T::dynamics:          return 0.5f * (band.dynamics + 1.0f);
        case T::low:
        case T::mid:
        case T::high:
        case T::presence:          return (band.toneDb[(size_t) ((int) target - (int) T::low)] + maxToneDb) / (2.0f * maxToneDb);
        case T::level:             return (band.levelDb + maxLevelDb) / (2.0f * maxLevelDb);
    }
    return 0.0f;
}

dsp::mod::EnvelopeFollower::Settings toDsp (const mod::Follower& f) noexcept
{
    return { f.attackMs, f.releaseMs, f.transient };
}

dsp::mod::EnvelopeGenerator::Settings toDsp (const mod::Generator& g) noexcept
{
    dsp::mod::EnvelopeGenerator::Settings s;
    s.thresholdDb = g.thresholdDb;
    s.delayMs = g.delayMs;
    s.attackMs = g.attackMs;
    s.decayMs = g.decayMs;
    s.sustain = g.sustain;
    s.holdMs = g.holdMs;
    s.releaseMs = g.releaseMs;
    s.attackSlope = g.attackSlope;
    s.decaySlope = g.decaySlope;
    s.releaseSlope = g.releaseSlope;
    s.neutralSustain = g.neutralSustain;
    return s;
}
} // namespace

SaturationModule::SaturationModule() noexcept : ModuleBase (ModuleId::saturation, true, true) {}

void SaturationModule::setParameters (const ModuleParameters& parameters) noexcept
{
    pending = parameters.sat;
    pending.numBands = juce::jlimit (1, maxBands, pending.numBands);
    for (auto& slope : pending.slopeIndices)
        slope = juce::jlimit (0, (int) dsp::sat::crossoverSlopes.size() - 1, slope);
    pending.oversamplingIndex = juce::jlimit (0, 3, pending.oversamplingIndex);
    updateSources();
}

void SaturationModule::prepareCore (double baseRate, int blockSize, int channels)
{
    baseSampleRate = baseRate;
    numChannels = juce::jlimit (1, dsp::sat::CrossoverNetwork::maxChannels, channels);
    const auto maxFactor = dsp::OversamplingEngine::factorForIndex (dsp::OversamplingEngine::maxFactorIndex);
    bandBuffer.setSize (maxBands * dsp::sat::CrossoverNetwork::maxChannels, blockSize * maxFactor, false, true, false);
    listenBuffer.setSize (stride, blockSize * maxFactor, false, true, false);

    (void) dsp::sat::CompensationTable::get(); // built here, never on the audio thread
    if (toneTables == nullptr || ! juce::exactlyEqual (toneTables->getBaseRate(), baseRate))
        toneTables = ToneTables::forBaseRate (baseRate);

    for (auto& f : followers)
        f.prepare (baseRate);
    for (auto& g : generators)
        g.prepare (baseRate);
    historyInterval = juce::jmax (1, juce::roundToInt (baseRate / mod::Monitor::historyRateHz));
    resetSources();

    setCoreSampleRate (baseRate);
}

void SaturationModule::setCoreSampleRate (double sampleRate) noexcept
{
    coreRate = sampleRate;
    factorIndex = juce::jlimit (0, dsp::OversamplingEngine::maxFactorIndex, juce::roundToInt (std::log2 (sampleRate / baseSampleRate)));
    factor = dsp::OversamplingEngine::factorForIndex (factorIndex);
    soloStep = (float) (1.0 / (soloFadeSeconds * sampleRate));
    listenStep = (float) (1.0 / (listenFadeSeconds * sampleRate));
    network.prepare (sampleRate);
    network.setModulationRange (dsp::sat::minCrossoverHz, dsp::sat::crossoverLimit (baseSampleRate));
    for (auto& band : bands)
    {
        band.prepare (sampleRate);
        band.setToneTables (toneTables.get(), factorIndex);
    }
    keepSources = true; // an oversampling change restarts the core; the sources (base rate) go on
    resetCore();
}

float SaturationModule::soloTarget (int band) const noexcept
{
    return ! pending.isSoloActive() || pending.isSoloed (band) ? 1.0f : 0.0f;
}

void SaturationModule::applyTargets (bool jump) noexcept
{
    network.setFrequencies (sanitiseCrossovers (pending.crossovers, network.getNumBands(), baseSampleRate), jump);
    for (int b = 0; b < maxBands; ++b)
        bands[(size_t) b].setTarget (pending.bands[(size_t) b]);
}

void SaturationModule::resetCore() noexcept
{
    const auto restart = keepSources || network.isStructureDifferent (pending.numBands, pending.slopeIndices);

    network.setStructure (pending.numBands, pending.slopeIndices);
    applyTargets (true);
    network.setModulation ({}, 0);
    for (int b = 0; b < maxBands; ++b)
    {
        bands[(size_t) b].reset();
        soloWeight[(size_t) b] = soloTarget (b);
    }

    bandOffsets = {};
    bandActive = {};
    crossoverOctaves = {};
    stepRemaining = 0;
    listenWeight = isListening() ? 1.0f : 0.0f;
    listenInput = isListening() ? pending.modulation.input (pending.listenSource) : -1;

    if (! restart)
        resetSources();
}

bool SaturationModule::needsCoreRestart() const noexcept
{
    return network.isStructureDifferent (pending.numBands, pending.slopeIndices);
}

bool SaturationModule::areBandsNeutral() const noexcept
{
    for (int b = 0; b < network.getNumBands(); ++b)
        if (! bands[(size_t) b].isNeutral() || soloWeight[(size_t) b] < 1.0f)
            return false;
    return true;
}

bool SaturationModule::isCoreNeutral() const noexcept
{
    if (! pending.isNeutral() || pending.modulation.hasSources() || isListening() || listenWeight > 0.0f || ! isModulationAtRest())
        return false;
    return areBandsNeutral();
}

bool SaturationModule::isCoreIdle() const noexcept
{
    // Sources but nothing connected: they run for the interface, the output is the input.
    return pending.isNeutral() && pending.modulation.hasSources() && ! pending.modulation.hasActiveSlots() && ! isListening()
           && ! (listenWeight > 0.0f) && isModulationAtRest() && areBandsNeutral();
}

bool SaturationModule::isListening() const noexcept
{
    return pending.listenSource >= 0 && pending.modulation.sourceExists (pending.listenSource);
}

bool SaturationModule::wantsSidechain() const noexcept
{
    const auto& m = pending.modulation;
    for (int s = 0; s < mod::maxSources; ++s)
        if (m.sourceExists (s) && m.input (s) == mod::inputSidechain)
            return true;
    return listenInput == mod::inputSidechain;
}

bool SaturationModule::isModulationAtRest() const noexcept
{
    if (network.isModulated())
        return false;
    for (const auto& band : bands)
        if (band.isModulated())
            return false;
    return true;
}

//==============================================================================
void SaturationModule::updateSources() noexcept
{
    const auto& m = pending.modulation;
    for (int f = 0; f < mod::maxFollowers; ++f)
    {
        const auto s = (size_t) mod::followerSource (f);
        const auto& settings = m.followers[(size_t) f];
        if (! settings.exists)
        {
            sourceRunning[s] = false;
            continue;
        }
        if (! sourceRunning[s])
            followers[(size_t) f].reset(); // a new source starts from rest
        followers[(size_t) f].setSettings (toDsp (settings));
        sourceRunning[s] = true;
    }

    for (int g = 0; g < mod::maxGenerators; ++g)
    {
        const auto s = (size_t) mod::generatorSource (g);
        const auto& settings = m.generators[(size_t) g];
        if (! settings.exists)
        {
            sourceRunning[s] = false;
            continue;
        }
        if (! sourceRunning[s])
            generators[(size_t) g].reset();
        generators[(size_t) g].setSettings (toDsp (settings));
        sourceRunning[s] = true;
    }
}

void SaturationModule::resetSources() noexcept
{
    for (auto& f : followers)
        f.reset();
    for (auto& g : generators)
        g.reset();
    sourceValue = {};
    slotAmount = {};
    historyLevel = {};
    historyCountdown = historyInterval;
}

void SaturationModule::runSources (const float* const* input, int channels, const SidechainBlock* sidechain,
                                   const float* const* bandSignals, int start, int numSamples) noexcept
{
    const auto& m = pending.modulation;

    // Which inputs are heard.
    std::array<bool, mod::numInputs> used {};
    auto anyRunning = false;
    for (int s = 0; s < mod::maxSources; ++s)
        if (sourceRunning[(size_t) s])
        {
            used[(size_t) m.input (s)] = true;
            anyRunning = true;
        }
    if (! anyRunning)
        return;

    const auto count = network.getNumBands();
    const auto sidechainChannels = sidechain != nullptr && (int) sidechain->getNumSamples() >= start + numSamples
                                       ? juce::jmin ((int) sidechain->getNumChannels(), stride)
                                       : 0;

    const auto peakOf = [this] (const float* const* signals, int numSignals, int from) noexcept
    {
        auto peak = 0.0f;
        for (int ch = 0; ch < numSignals; ++ch)
            for (int k = from; k < from + factor; ++k)
                peak = juce::jmax (peak, std::abs (signals[ch][k]));
        return peak;
    };

    std::array<const float*, stride> sidechainPointers {};
    for (int ch = 0; ch < sidechainChannels; ++ch)
        sidechainPointers[(size_t) ch] = sidechain->getChannelPointer ((size_t) ch);

    std::array<float, mod::numInputs> peaks {};
    for (int from = start; from + factor <= start + numSamples; from += factor)
    {
        // Peaks of each heard input over this base-rate sample.
        if (used[(size_t) mod::inputMain])
            peaks[(size_t) mod::inputMain] = peakOf (input, channels, from);
        if (used[(size_t) mod::inputSidechain])
            peaks[(size_t) mod::inputSidechain] = peakOf (sidechainPointers.data(), sidechainChannels, from);
        for (int b = 0; b < maxBands; ++b)
        {
            const auto i = (size_t) mod::bandInput (b);
            if (used[i])
                peaks[i] = b < count ? peakOf (bandSignals + b * stride, channels, from) : 0.0f;
        }

        for (int f = 0; f < mod::maxFollowers; ++f)
        {
            const auto s = (size_t) mod::followerSource (f);
            if (sourceRunning[s])
            {
                sourceValue[s] = followers[(size_t) f].process (peaks[(size_t) m.input ((int) s)]);
                historyLevel[s] = juce::jmax (historyLevel[s], dsp::mod::unitFromDb (followers[(size_t) f].getInputDb()));
            }
        }
        for (int g = 0; g < mod::maxGenerators; ++g)
        {
            const auto s = (size_t) mod::generatorSource (g);
            if (sourceRunning[s])
            {
                sourceValue[s] = generators[(size_t) g].process (peaks[(size_t) m.input ((int) s)]);
                historyLevel[s] = juce::jmax (historyLevel[s], dsp::mod::unitFromDb (generators[(size_t) g].getInputDb()));
            }
        }

        // A history point for the interface every 1/128 s.
        if (--historyCountdown <= 0)
        {
            historyCountdown = historyInterval;
            if (pendingHistory < maxPendingHistory)
            {
                for (size_t s = 0; s < (size_t) mod::maxSources; ++s)
                {
                    pendingHistoryIn[(size_t) pendingHistory][s] = sourceRunning[s] ? historyLevel[s] : 0.0f;
                    pendingHistoryOut[(size_t) pendingHistory][s] = sourceRunning[s] ? sourceValue[s] : 0.0f;
                }
                ++pendingHistory;
            }
            historyLevel = {};
        }
    }
}

void SaturationModule::computeModulation() noexcept
{
    const auto& m = pending.modulation;
    const auto value = [this] (int source) noexcept
    {
        return source >= 0 && source < mod::maxSources && sourceRunning[(size_t) source] ? sourceValue[(size_t) source] : 0.0f;
    };

    // Amount of each slot, moved by the slots that modulate it (one level).
    for (int k = 0; k < mod::maxSlots; ++k)
        slotAmount[(size_t) k] = m.slots[(size_t) k].amount;
    for (int k = 0; k < mod::maxSlots; ++k)
    {
        const auto& slot = m.slots[(size_t) k];
        if (m.isSlotActive (k) && slot.target.kind == mod::TargetKind::slot)
            slotAmount[(size_t) slot.target.index] += (slot.inverted ? -1.0f : 1.0f) * slot.amount * value (slot.source);
    }
    for (auto& a : slotAmount)
        a = juce::jlimit (0.0f, 1.0f, a);

    // Each destination: the sum of its slots, in the knob's 0–1 scale.
    for (auto& b : bandOffsets)
        b.fill (0.0f);
    for (auto& b : bandActive)
        b.fill (false);
    crossoverOctaves.fill (0.0);

    for (int k = 0; k < mod::maxSlots; ++k)
    {
        const auto& slot = m.slots[(size_t) k];
        if (! m.isSlotActive (k) || slot.target.kind == mod::TargetKind::slot)
            continue;
        const auto contribution = (slot.inverted ? -1.0f : 1.0f) * slotAmount[(size_t) k] * value (slot.source);
        if (slot.target.kind == mod::TargetKind::band)
        {
            bandOffsets[(size_t) slot.target.band][(size_t) slot.target.field] += contribution;
            bandActive[(size_t) slot.target.band][(size_t) slot.target.field] = true;
        }
        else if (slot.target.kind == mod::TargetKind::crossover)
        {
            crossoverOctaves[(size_t) slot.target.index] += contribution * crossoverKnobOctaves;
        }
    }
}

void SaturationModule::captureListen (const float* const* input, int channels, const SidechainBlock* sidechain,
                                      const float* const* bandSignals, int start, int numSamples) noexcept
{
    if (isListening())
        listenInput = pending.modulation.input (pending.listenSource);
    if (listenInput < 0 || ! (isListening() || listenWeight > 0.0f))
        return;

    for (int ch = 0; ch < stride; ++ch)
    {
        auto* destination = listenBuffer.getWritePointer (ch) + start;
        const float* source = nullptr;
        if (listenInput == mod::inputMain)
            source = input[juce::jmin (ch, channels - 1)];
        else if (listenInput == mod::inputSidechain)
        {
            if (sidechain != nullptr && sidechain->getNumChannels() > 0 && (int) sidechain->getNumSamples() >= start + numSamples)
                source = sidechain->getChannelPointer ((size_t) juce::jmin (ch, (int) sidechain->getNumChannels() - 1));
        }
        else if (const auto b = listenInput - mod::inputBand0; b < network.getNumBands())
            source = bandSignals[b * stride + juce::jmin (ch, channels - 1)];

        if (source != nullptr)
            juce::FloatVectorOperations::copy (destination, source + start, numSamples);
        else
            juce::FloatVectorOperations::clear (destination, numSamples);
    }
}

//==============================================================================
void SaturationModule::processCore (juce::dsp::AudioBlock<float> block, const SidechainBlock* sidechain) noexcept
{
    applyTargets (false);

    const auto numSamples = (int) block.getNumSamples();
    const auto channels = juce::jmin ((int) block.getNumChannels(), numChannels);
    if (numSamples == 0 || channels == 0 || numSamples > bandBuffer.getNumSamples())
        return;

    ranThisBlock = true;
    keepSources = false;
    const auto count = network.getNumBands();

    std::array<const float*, stride> input {};
    for (int ch = 0; ch < channels; ++ch)
        input[(size_t) ch] = block.getChannelPointer ((size_t) ch);

    std::array<float*, maxBands * stride> outputs {};
    for (int i = 0; i < maxBands * stride; ++i)
        outputs[(size_t) i] = bandBuffer.getWritePointer (i);

    const auto& modulation = pending.modulation;
    const auto stepped = modulation.hasActiveSlots() || ! isModulationAtRest();

    if (! stepped)
    {
        // Exactly as without modulation; the sources (if any) only listen.
        network.process (input.data(), channels, outputs.data(), numSamples);
        runSources (input.data(), channels, sidechain, outputs.data(), 0, numSamples);
        captureListen (input.data(), channels, sidechain, outputs.data(), 0, numSamples);
        for (int b = 0; b < count; ++b)
            bands[(size_t) b].process (outputs.data() + b * stride, channels, numSamples);
    }
    else
    {
        std::array<const float*, stride> stepInput {};
        std::array<float*, maxBands * stride> stepOutputs {};

        for (int start = 0; start < numSamples;)
        {
            if (stepRemaining <= 0)
                stepRemaining = modulationStepSamples * factor;
            const auto length = juce::jmin (stepRemaining, numSamples - start);

            for (int ch = 0; ch < channels; ++ch)
                stepInput[(size_t) ch] = input[(size_t) ch] + start;
            for (int i = 0; i < maxBands * stride; ++i)
                stepOutputs[(size_t) i] = outputs[(size_t) i] + start;

            // Crossovers first, with the modulation of the previous step.
            network.setModulation (crossoverOctaves, length);
            network.process (stepInput.data(), channels, stepOutputs.data(), length);

            // Sources over this step, then where each destination goes by its end.
            runSources (input.data(), channels, sidechain, outputs.data(), start, length);
            computeModulation();
            captureListen (input.data(), channels, sidechain, outputs.data(), start, length);

            for (int b = 0; b < count; ++b)
            {
                auto& band = bands[(size_t) b];
                band.setModulation (bandActive[(size_t) b], bandOffsets[(size_t) b], length);
                band.process (stepOutputs.data() + b * stride, channels, length);
            }

            stepRemaining -= length;
            start += length;
        }
    }

    // Sum, with each band's solo weight.
    for (int ch = 0; ch < channels; ++ch)
        block.getSingleChannelBlock ((size_t) ch).clear();

    for (int b = 0; b < count; ++b)
    {
        auto& weight = soloWeight[(size_t) b];
        const auto target = soloTarget (b);

        if (juce::exactlyEqual (weight, target))
        {
            if (weight > 0.0f)
                for (int ch = 0; ch < channels; ++ch)
                    juce::FloatVectorOperations::add (block.getChannelPointer ((size_t) ch), outputs[(size_t) (b * stride + ch)], numSamples);
            continue;
        }

        for (int i = 0; i < numSamples; ++i)
        {
            weight = target > weight ? juce::jmin (target, weight + soloStep) : juce::jmax (target, weight - soloStep);
            for (int ch = 0; ch < channels; ++ch)
                block.getChannelPointer ((size_t) ch)[i] += weight * outputs[(size_t) (b * stride + ch)][i];
        }
    }

    // "Escuchar": the input of a source instead of the output, over any solo.
    const auto listenTarget = isListening() ? 1.0f : 0.0f;
    if (listenInput >= 0 && (listenWeight > 0.0f || listenTarget > 0.0f))
    {
        for (int i = 0; i < numSamples; ++i)
        {
            listenWeight = listenTarget > listenWeight ? juce::jmin (listenTarget, listenWeight + listenStep)
                                                       : juce::jmax (listenTarget, listenWeight - listenStep);
            for (int ch = 0; ch < channels; ++ch)
            {
                auto* out = block.getChannelPointer ((size_t) ch);
                out[i] += listenWeight * (listenBuffer.getSample (ch, i) - out[i]);
            }
        }
        if (! (listenWeight > 0.0f))
            listenInput = -1;
    }
}

void SaturationModule::copyCoreStateFrom (const ModuleBase& other) noexcept
{
    const auto* o = dynamic_cast<const SaturationModule*> (&other);
    if (o == nullptr)
        return;

    pending = o->pending;
    network = o->network;
    bands = o->bands;
    soloWeight = o->soloWeight;

    for (size_t f = 0; f < followers.size(); ++f)
        followers[f].copyStateFrom (o->followers[f]);
    for (size_t g = 0; g < generators.size(); ++g)
        generators[g].copyStateFrom (o->generators[g]);
    sourceRunning = o->sourceRunning;
    sourceValue = o->sourceValue;
    bandOffsets = o->bandOffsets;
    bandActive = o->bandActive;
    crossoverOctaves = o->crossoverOctaves;
    slotAmount = o->slotAmount;
    stepRemaining = o->stepRemaining;
    keepSources = o->keepSources;
    listenWeight = o->listenWeight;
    listenInput = o->listenInput;
    historyLevel = o->historyLevel;
    historyCountdown = o->historyCountdown;
    for (auto& band : bands)
        band.setToneTables (toneTables.get(), factorIndex);
}

//==============================================================================
void SaturationModule::observe (juce::dsp::AudioBlock<const float>, juce::dsp::AudioBlock<const float>, const SidechainBlock*,
                                bool) noexcept
{
    publishLive();
    ranThisBlock = false;
    pendingHistory = 0;
}

void SaturationModule::publishLive() noexcept
{
    if (monitor == nullptr)
        return;

    const auto& m = pending.modulation;

    for (int s = 0; s < mod::maxSources; ++s)
    {
        auto& live = monitor->sources[(size_t) s];
        const auto running = ranThisBlock && sourceRunning[(size_t) s];
        live.running.store (running, std::memory_order_relaxed);
        if (! running)
            continue;
        live.output.store (sourceValue[(size_t) s], std::memory_order_relaxed);
        if (mod::isFollower (s))
        {
            live.inputDb.store (followers[(size_t) s].getInputDb(), std::memory_order_relaxed);
        }
        else
        {
            const auto& g = generators[(size_t) (s - mod::maxFollowers)];
            live.inputDb.store (g.getInputDb(), std::memory_order_relaxed);
            live.stage.store ((int) g.getStage(), std::memory_order_relaxed);
            live.progress.store (g.getStageProgress(), std::memory_order_relaxed);
            live.gateOpen.store (g.isGateOpen(), std::memory_order_relaxed);
        }
    }

    for (int i = 0; i < pendingHistory; ++i)
        monitor->pushHistory (pendingHistoryIn[(size_t) i], pendingHistoryOut[(size_t) i]);

    // Destinations: knob + modulation, in the knob's 0–1 scale (−1: not modulated).
    const auto stepped = ranThisBlock && m.hasActiveSlots();
    for (int b = 0; b < maxBands; ++b)
        for (int t = 0; t < mod::numBandTargets; ++t)
        {
            const auto active = stepped && bandActive[(size_t) b][(size_t) t];
            const auto knob = unitOfKnob (pending.bands[(size_t) b], (mod::BandTarget) t);
            monitor->destinations[(size_t) mod::bandDestination (b, (mod::BandTarget) t)].store (
                active ? juce::jlimit (0.0f, 1.0f, knob + bandOffsets[(size_t) b][(size_t) t]) : -1.0f, std::memory_order_relaxed);
        }

    for (int j = 0; j < maxCrossovers; ++j)
    {
        const auto active = stepped && j < network.getNumBands() - 1 && m.isTargetModulated (mod::Target::forCrossover (j));
        const auto unit = std::log2 (network.getAppliedFrequency (j) / dsp::sat::minCrossoverHz) / crossoverKnobOctaves;
        monitor->destinations[(size_t) mod::crossoverDestination (j)].store (active ? (float) juce::jlimit (0.0, 1.0, (double) unit) : -1.0f,
                                                                              std::memory_order_relaxed);
    }

    for (int k = 0; k < mod::maxSlots; ++k)
        monitor->destinations[(size_t) mod::slotDestination (k)].store (stepped && m.isSlotActive (k) ? slotAmount[(size_t) k] : -1.0f,
                                                                         std::memory_order_relaxed);
}

} // namespace pm::sat
