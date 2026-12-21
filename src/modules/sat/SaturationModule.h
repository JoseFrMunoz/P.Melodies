// SPDX-License-Identifier: AGPL-3.0-or-later
// Copyright (C) 2026 JoseFrMunoz
// This file is part of P.Melodies. See LICENSE for the full license text.

#pragma once

#include "core/ModuleBase.h"
#include "dsp/mod/EnvelopeFollower.h"
#include "dsp/mod/EnvelopeGenerator.h"
#include "dsp/sat/Crossover.h"
#include "modules/sat/SatModulationMonitor.h"
#include "modules/sat/SaturationBand.h"
#include "modules/sat/SatParameters.h"
#include "modules/sat/ToneTables.h"

#include <array>
#include <memory>

namespace pm::sat
{

/**
    The multiband saturation (§6, docs/dsp/saturacion.md).

        input ─ crossovers (1–6 bands, flat sum) ─┬─ band 1 ─┐
                                                  ├─ …       ├─ × solo weight ─ sum ─ (listen) ─ output
                                                  └─ band N ─┘

    - Runs at the oversampled rate: its Off / 2x / 4x / 8x selector or the global quality,
      whichever is higher. No latency of its own.
    - Solo (several bands at once) crossfades each band in or out over 20 ms.
    - Neutral (bit-exact, nothing computed) while every band is neutral, no band is in solo and
      there is no modulation source: the default single band at drive 0, or several bands at
      drive 0. With sources but nothing connected it stays on standby: the sources run (the
      interface shows them) and the output is still the input, bit-exact.
    - Changing the number of bands or the slope rebuilds the crossovers: the wet path restarts
      (fade to the dry path, reset, pre-roll, fade in) instead of clicking.

    Modulation (§12, «Saturación: modulación»; docs/dsp/saturacion.md, §13):
    - The sources (4 followers, 4 generators) run at the base rate, so their times do not depend
      on the oversampling; they hear the input, the sidechain or a band (its peaks over each base
      sample). A restart (bands, slope, oversampling) keeps them going; a reset of the host or
      switching the module on again starts them from rest.
    - With some slot on, the block is processed in steps of 16 base samples: crossovers, then
      the sources over that step, then the modulation of each destination (reached linearly
      over the step by the bands), then the bands. The crossovers use the modulation of the
      previous step, which also breaks the loop of a band follower that moves its own crossover.
    - Without any slot on (and nothing returning to rest) the block is processed exactly as
      without modulation.
    - "Escuchar" plays the input of a source (input, sidechain or band) instead of the output,
      over any solo (answer 4), crossfading in 20 ms.
*/
class SaturationModule final : public ModuleBase
{
public:
    SaturationModule() noexcept;

    void setParameters (const ModuleParameters& parameters) noexcept override;

    /** Where the heard saturation sends the live modulation values (the engine's). Set before playing. */
    void setMonitor (mod::Monitor* destination) noexcept { monitor = destination; }

    static constexpr double soloFadeSeconds = 0.020;
    static constexpr double listenFadeSeconds = 0.020;
    static constexpr int modulationStepSamples = 16; // base-rate samples per modulation step

protected:
    void prepareCore (double baseRate, int blockSize, int numChannels) override;
    void setCoreSampleRate (double sampleRate) noexcept override;
    void resetCore() noexcept override;
    void processCore (juce::dsp::AudioBlock<float> block, const SidechainBlock* sidechain) noexcept override;
    bool isCoreNeutral() const noexcept override;
    bool isCoreIdle() const noexcept override;
    bool needsCoreRestart() const noexcept override;
    bool wantsSidechain() const noexcept override;
    int getRequestedOversamplingIndex() const noexcept override { return pending.oversamplingIndex; }
    void copyCoreStateFrom (const ModuleBase& other) noexcept override;
    void observe (juce::dsp::AudioBlock<const float> alignedInput, juce::dsp::AudioBlock<const float> output,
                  const SidechainBlock* sidechain, bool wetHeard) noexcept override;

private:
    static constexpr int stride = dsp::sat::CrossoverNetwork::maxChannels;
    static constexpr int maxPendingHistory = 32;

    void applyTargets (bool jump) noexcept;
    float soloTarget (int band) const noexcept;
    bool areBandsNeutral() const noexcept;

    // Modulation.
    void updateSources() noexcept;
    void resetSources() noexcept;
    bool isModulationAtRest() const noexcept;
    bool isListening() const noexcept;
    void runSources (const float* const* input, int channels, const SidechainBlock* sidechain, const float* const* bandSignals,
                     int start, int numSamples) noexcept;
    void computeModulation() noexcept;
    void captureListen (const float* const* input, int channels, const SidechainBlock* sidechain,
                        const float* const* bandSignals, int start, int numSamples) noexcept;
    void publishLive() noexcept;

    Parameters pending;
    dsp::sat::CrossoverNetwork network;
    std::array<SaturationBand, maxBands> bands;
    std::array<float, maxBands> soloWeight {};
    float soloStep = 1.0f;

    juce::AudioBuffer<float> bandBuffer; // maxBands × 2 channels, at the highest rate
    double baseSampleRate = 44100.0;
    double coreRate = 44100.0;
    int numChannels = 2;
    int factorIndex = 0;
    int factor = 1;

    // Modulation sources and what they do now.
    std::shared_ptr<const ToneTables> toneTables;
    std::array<dsp::mod::EnvelopeFollower, mod::maxFollowers> followers;
    std::array<dsp::mod::EnvelopeGenerator, mod::maxGenerators> generators;
    std::array<bool, mod::maxSources> sourceRunning {};
    std::array<float, mod::maxSources> sourceValue {};
    std::array<std::array<float, mod::numBandTargets>, maxBands> bandOffsets {};
    std::array<std::array<bool, mod::numBandTargets>, maxBands> bandActive {};
    std::array<double, maxCrossovers> crossoverOctaves {};
    std::array<float, mod::maxSlots> slotAmount {};
    int stepRemaining = 0;   // core samples left in the current modulation step
    bool keepSources = false; // the next reset is a restart: the sources go on

    // "Escuchar".
    juce::AudioBuffer<float> listenBuffer; // 2 channels at the highest rate
    float listenWeight = 0.0f;
    float listenStep = 1.0f;
    int listenInput = -1; // input heard (kept while fading out)

    // For the interface (the heard set publishes in observe()).
    mod::Monitor* monitor = nullptr;
    std::array<float, mod::maxSources> historyLevel {};
    int historyInterval = 1;
    int historyCountdown = 1;
    std::array<std::array<float, mod::maxSources>, maxPendingHistory> pendingHistoryIn {};
    std::array<std::array<float, mod::maxSources>, maxPendingHistory> pendingHistoryOut {};
    int pendingHistory = 0;
    bool ranThisBlock = false;
};

} // namespace pm::sat
