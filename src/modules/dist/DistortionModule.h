// SPDX-License-Identifier: AGPL-3.0-or-later
// Copyright (C) 2026 JoseFrMunoz
// This file is part of P.Melodies. See LICENSE for the full license text.

#pragma once

#include "core/ModuleBase.h"
#include "dsp/dist/DistortionCurves.h"
#include "dsp/dist/DistortionScope.h"
#include "dsp/eq/SvfCascade.h"
#include "modules/dist/DistParameters.h"

#include <array>

namespace pm::dist
{

/**
    The full-band distortion (§7, §12 «Distorsión: respuestas de P.P.», docs/dsp/distorsion.md).

        x ─ pre HP ─ pre LP ─ p ─┬─ × drive ─ curve of the mode ─ (hold) ─ − p ─ DC block ─ + p ─ tone ─┐
                                 └───────────────────────────────────────────────────────────────────────┤
        x ─────────────────────────────────────────────────────────────── × (1 − mix) ──── + × mix ──────┴─ × output

    - Runs at the oversampled rate: its Off / 2x / 4x / 8x selector or the global quality,
      whichever is higher. No latency of its own. Bitcrusher and Downsample too (answer 8): Off
      is their rawest version.
    - Only the distortion residual (curve − p) goes through the 5 Hz DC blocker, so a curve
      that is the identity leaves the wet path exactly equal to p (the default passes a signal
      below 0 dBFS unchanged), while asymmetric curves leave no offset.
    - The dry part of the mix is the module input, untouched by the pre filters (answer 5).
      Output comes after the mix (answer 3). No automatic drive compensation (answer 2).
    - The pre filters and the tone do nothing at the ends / centre of their ranges: they glide
      in from (and out to) the identity, so switching them on does not click.
    - Drive, mix, output and bits glide over 20 ms; the filters glide between designs; a mode
      change crossfades the two curves over 20 ms.
    - Neutral (bit-exact, nothing computed) at mix 0 and output 0 dB.
    - On standby (bit-exact, like the compressor at 0 dB) while the settings make the wet path an
      identity for anything within ±1 (Hard clip or Foldback at drive 0, pre filters open, tone
      flat, output 0 dB) and nothing has gone past ±1 for 50 ms. So the default settings do not
      touch the signal below 0 dBFS even with the global quality's oversampling on. The core sees
      the input a module latency before it reaches the output, which gives the 1 ms fade in.
*/
class DistortionModule final : public ModuleBase
{
public:
    DistortionModule() noexcept;

    void setParameters (const ModuleParameters& parameters) noexcept override;

    /** Where the heard distortion sends its waveform (the engine's). Set before playing. */
    void setScope (dsp::dist::DistortionScope* destination) noexcept { scope = destination; }

    static constexpr double glideSeconds = 0.020;
    static constexpr double modeFadeSeconds = 0.020;
    static constexpr double dcBlockHz = 5.0;
    static constexpr double standbyQuietSeconds = 0.050;
    static constexpr float standbyResidual = 1.0e-4f; // −80 dB left in the DC blocker

protected:
    void prepareCore (double baseRate, int blockSize, int numChannels) override;
    void setCoreSampleRate (double sampleRate) noexcept override;
    void resetCore() noexcept override;
    void processCore (juce::dsp::AudioBlock<float> block, const SidechainBlock* sidechain) noexcept override;
    bool isCoreNeutral() const noexcept override { return pending.isNeutral(); }
    bool isCoreIdle() const noexcept override;
    int getRequestedOversamplingIndex() const noexcept override { return pending.oversamplingIndex; }
    void copyCoreStateFrom (const ModuleBase& other) noexcept override;
    void observe (juce::dsp::AudioBlock<const float> alignedInput, juce::dsp::AudioBlock<const float> output,
                  const SidechainBlock* sidechain, bool wetHeard) noexcept override;

private:
    using LinearSmoother = juce::SmoothedValue<float, juce::ValueSmoothingTypes::Linear>;
    using GainSmoother = juce::SmoothedValue<float, juce::ValueSmoothingTypes::Multiplicative>;
    static constexpr int maxChannels = dsp::eq::SvfCascade::maxChannels;

    /** A filter of the wet path that can glide in from the identity and out to it. */
    struct GlideFilter
    {
        dsp::eq::SvfCascade cascade;
        dsp::eq::BandSettings applied;
        bool active = false;    // processing (on, or gliding out)
        bool wantedOn = false;  // where it is going
        int offRemaining = 0;   // samples left of the glide out
    };

    void applySettings (bool jump) noexcept;
    void updateFilter (GlideFilter& filter, bool on, const dsp::eq::BandSettings& settings, bool jump) noexcept;
    void processFilter (GlideFilter& filter, float* frame, int channels) noexcept;
    float shapeSample (dsp::dist::Mode mode, float u, float step, int channel) noexcept;

    Parameters pending;
    dsp::dist::DistortionScope* scope = nullptr;

    GlideFilter highPass, lowPass, tone;
    GainSmoother drive, output;
    LinearSmoother mix, bits;
    std::array<dsp::dist::SampleHold, maxChannels> hold {};
    double holdIncrement = 1.0; // Downsample: wanted rate / core rate
    std::array<float, maxChannels> dcState {};
    float dcPole = 0.0f;

    dsp::dist::Mode mode = dsp::dist::defaultMode;
    dsp::dist::Mode previousMode = dsp::dist::defaultMode;
    float modeFade = 1.0f; // weight of `mode` against `previousMode`
    float modeStep = 1.0f;

    int quietSamples = 0;       // core samples since the driven signal last went past ±1
    int quietSamplesNeeded = 1;

    double baseSampleRate = 44100.0;
    double coreRate = 44100.0;
    int numChannels = 2;
    int glideSamples = 1;
};

} // namespace pm::dist
