// SPDX-License-Identifier: AGPL-3.0-or-later
// Copyright (C) 2026 JoseFrMunoz
// This file is part of P.Melodies. See LICENSE for the full license text.

#include "modules/sat/SaturationModule.h"

#include "core/ModuleParameters.h"

namespace pm::sat
{

SaturationModule::SaturationModule() noexcept : ModuleBase (ModuleId::saturation, true) {}

void SaturationModule::setParameters (const ModuleParameters& parameters) noexcept
{
    pending = parameters.sat;
    pending.numBands = juce::jlimit (1, maxBands, pending.numBands);
    for (auto& slope : pending.slopeIndices)
        slope = juce::jlimit (0, (int) dsp::sat::crossoverSlopes.size() - 1, slope);
    pending.oversamplingIndex = juce::jlimit (0, 3, pending.oversamplingIndex);
}

void SaturationModule::prepareCore (double baseRate, int blockSize, int channels)
{
    baseSampleRate = baseRate;
    numChannels = juce::jlimit (1, dsp::sat::CrossoverNetwork::maxChannels, channels);
    const auto maxFactor = dsp::OversamplingEngine::factorForIndex (dsp::OversamplingEngine::maxFactorIndex);
    bandBuffer.setSize (maxBands * dsp::sat::CrossoverNetwork::maxChannels, blockSize * maxFactor, false, true, false);

    (void) dsp::sat::CompensationTable::get(); // built here, never on the audio thread
    setCoreSampleRate (baseRate);
}

void SaturationModule::setCoreSampleRate (double sampleRate) noexcept
{
    coreRate = sampleRate;
    soloStep = (float) (1.0 / (soloFadeSeconds * sampleRate));
    network.prepare (sampleRate);
    for (auto& band : bands)
        band.prepare (sampleRate);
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
    network.setStructure (pending.numBands, pending.slopeIndices);
    applyTargets (true);
    for (int b = 0; b < maxBands; ++b)
    {
        bands[(size_t) b].reset();
        soloWeight[(size_t) b] = soloTarget (b);
    }
}

bool SaturationModule::needsCoreRestart() const noexcept
{
    return network.isStructureDifferent (pending.numBands, pending.slopeIndices);
}

bool SaturationModule::isCoreNeutral() const noexcept
{
    if (! pending.isNeutral())
        return false;

    for (int b = 0; b < network.getNumBands(); ++b)
        if (! bands[(size_t) b].isNeutral() || soloWeight[(size_t) b] < 1.0f)
            return false;
    return true;
}

void SaturationModule::processCore (juce::dsp::AudioBlock<float> block, const SidechainBlock*) noexcept
{
    applyTargets (false);

    const auto numSamples = (int) block.getNumSamples();
    const auto channels = juce::jmin ((int) block.getNumChannels(), numChannels);
    if (numSamples == 0 || channels == 0 || numSamples > bandBuffer.getNumSamples())
        return;

    constexpr auto stride = dsp::sat::CrossoverNetwork::maxChannels;
    const auto count = network.getNumBands();

    std::array<const float*, stride> input {};
    for (int ch = 0; ch < channels; ++ch)
        input[(size_t) ch] = block.getChannelPointer ((size_t) ch);

    std::array<float*, maxBands * stride> outputs {};
    for (int i = 0; i < maxBands * stride; ++i)
        outputs[(size_t) i] = bandBuffer.getWritePointer (i);

    network.process (input.data(), channels, outputs.data(), numSamples);

    for (int b = 0; b < count; ++b)
        bands[(size_t) b].process (outputs.data() + b * stride, channels, numSamples);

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
}

} // namespace pm::sat
