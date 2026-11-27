// SPDX-License-Identifier: AGPL-3.0-or-later
// Copyright (C) 2026 JoseFrMunoz
// This file is part of P.Melodies. See LICENSE for the full license text.

#pragma once

#include "core/ModuleBase.h"
#include "dsp/sat/Crossover.h"
#include "modules/sat/SaturationBand.h"
#include "modules/sat/SatParameters.h"

#include <array>

namespace pm::sat
{

/**
    The multiband saturation (§6, docs/dsp/saturacion.md).

        input ─ crossovers (1–6 bands, flat sum) ─┬─ band 1 ─┐
                                                  ├─ …       ├─ × solo weight ─ sum ─ output
                                                  └─ band N ─┘

    - Runs at the oversampled rate: its Off / 2x / 4x / 8x selector or the global quality,
      whichever is higher. No latency of its own.
    - Solo (several bands at once) crossfades each band in or out over 20 ms.
    - Neutral (bit-exact, nothing computed) while every band is neutral and no band is in solo:
      the default single band at drive 0, or several bands at drive 0.
    - Changing the number of bands or the slope rebuilds the crossovers: the wet path restarts
      (fade to the dry path, reset, pre-roll, fade in) instead of clicking.
*/
class SaturationModule final : public ModuleBase
{
public:
    SaturationModule() noexcept;

    void setParameters (const ModuleParameters& parameters) noexcept override;

    static constexpr double soloFadeSeconds = 0.020;

protected:
    void prepareCore (double baseRate, int blockSize, int numChannels) override;
    void setCoreSampleRate (double sampleRate) noexcept override;
    void resetCore() noexcept override;
    void processCore (juce::dsp::AudioBlock<float> block, const SidechainBlock* sidechain) noexcept override;
    bool isCoreNeutral() const noexcept override;
    bool needsCoreRestart() const noexcept override;
    int getRequestedOversamplingIndex() const noexcept override { return pending.oversamplingIndex; }
    void copyCoreStateFrom (const ModuleBase& other) noexcept override;

private:
    void applyTargets (bool jump) noexcept;
    float soloTarget (int band) const noexcept;

    Parameters pending;
    dsp::sat::CrossoverNetwork network;
    std::array<SaturationBand, maxBands> bands;
    std::array<float, maxBands> soloWeight {};
    float soloStep = 1.0f;

    juce::AudioBuffer<float> bandBuffer; // maxBands × 2 channels, at the highest rate
    double baseSampleRate = 44100.0;
    double coreRate = 44100.0;
    int numChannels = 2;
};

} // namespace pm::sat
