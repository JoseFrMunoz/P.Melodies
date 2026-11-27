// SPDX-License-Identifier: AGPL-3.0-or-later
// Copyright (C) 2026 JoseFrMunoz
// This file is part of P.Melodies. See LICENSE for the full license text.

#pragma once

#include "dsp/eq/SvfCascade.h"
#include "dsp/sat/StyleShaper.h"
#include "modules/sat/SatParameters.h"

#include <juce_audio_basics/juce_audio_basics.h>

#include <array>

namespace pm::sat
{

/**
    One band of the multiband saturation at run time (docs/dsp/saturacion.md, §3–6):

        x ─┬─ + feedback ─ style (drive, dynamics) ─┬─ tone ─ mix with x ─ × level ─ bypass ─ out
           │      └── band-pass at Frec. FB ◄───────┘
           └─ level detector (dynamics, feedback gate)

    - Drive, mix, feedback, dynamics, level and the tone gains glide over 20 ms; the feedback
      frequency glides in octaves. Filters are redesigned every 32 samples while gliding.
    - Dynamics: a peak detector (1 ms attack, 60 ms release, the loudest channel) moves the drive
      0.5 dB per dB away from −18 dBFS at ±100, up to ±12 dB (answer 4 of §12).
    - Feedback: the style's output, band-passed at Frec. FB (Q 3) and softly limited to −6 dBFS,
      is added to the input. At 100 % the loop gain is 1.25, enough to sustain a tone the curve
      keeps bounded. A gate closes the loop when the band input stays below −60 dBFS, so it dies
      out within a second after the music stops (answer 3).
    - A style change crossfades the old and new shapers over 20 ms. Bypass fades over 20 ms.
    - While its settings are neutral and nothing glides, the band is skipped: the output is the
      input, exactly, and its state is cleared.
*/
class SaturationBand
{
public:
    static constexpr int maxChannels = 2;
    static constexpr double glideSeconds = 0.020;
    static constexpr double styleFadeSeconds = 0.020;
    static constexpr int updateInterval = 32;

    static constexpr double attackSeconds = 0.001;
    static constexpr double releaseSeconds = 0.060;
    static constexpr float dynamicsReferenceDb = -18.0f;
    static constexpr float dynamicsDbPerDb = 0.5f;
    static constexpr float maxDynamicsOffsetDb = 12.0f;

    static constexpr float feedbackQ = 3.0f;
    static constexpr float feedbackMaxLoopGain = 1.25f;
    static constexpr float feedbackLimit = 0.5f;      // −6 dBFS
    static constexpr float gateThreshold = 0.001f;    // −60 dBFS
    static constexpr double gateOpenSeconds = 0.010;
    static constexpr double gateCloseSeconds = 0.100;

    /** Tone filters (answer 5): low shelf, mid bell, high shelf, presence bell. */
    static constexpr std::array<float, numToneBands> toneHz { 100.0f, 1000.0f, 8000.0f, 4000.0f };
    static constexpr std::array<float, numToneBands> toneQ { 0.7f, 0.7f, 0.7f, 1.0f };

    void prepare (double sampleRate) noexcept;

    /** Jumps to the targets and clears every state. */
    void reset() noexcept;

    /** New target settings (once per block). */
    void setTarget (const BandParameters& parameters) noexcept;

    /** Processes a block in place. */
    void process (float* const* channels, int numChannels, int numSamples) noexcept;

    /** True while the output is exactly the input: neutral settings, nothing gliding. */
    bool isNeutral() const noexcept { return target.isNeutral() && isSettled(); }

    /** Drive the band is at right now, including the dynamics (dB), for the display. */
    float getEffectiveDriveDb() const noexcept { return effectiveDriveDb; }

private:
    using LinearSmoother = juce::SmoothedValue<float, juce::ValueSmoothingTypes::Linear>;

    struct ToneFilter
    {
        dsp::eq::SvfCascade cascade;
        float appliedDb = 0.0f;
        bool active = false;
    };

    bool isSettled() const noexcept;
    void clearState() noexcept;
    void updateBlockRate (int rampSamples) noexcept;
    void updateFeedbackFilter() noexcept;
    float compensation (int shaper, float driveDb) const noexcept;

    double sampleRate = 44100.0;
    BandParameters target;

    LinearSmoother drive, mix, feedback, dynamics, levelDb, active;
    std::array<LinearSmoother, numToneBands> tone;
    float logFeedbackHz = 0.0f, logFeedbackTarget = 0.0f, logFeedbackStep = 0.0f;
    int feedbackGlideRemaining = 0;
    int glideLength = 1;

    std::array<dsp::sat::StyleShaper, 2> shapers;
    int activeShaper = 0;
    float styleFade = 1.0f; // weight of the active shaper while the other fades out
    float styleFadeStep = 1.0f;

    std::array<ToneFilter, numToneBands> toneFilters;

    // Feedback band-pass (TPT state-variable, float) and its gate.
    float fbA1 = 0.0f, fbA2 = 0.0f, fbA3 = 0.0f, fbK = 1.0f / feedbackQ;
    std::array<float, maxChannels> fbS1 {}, fbS2 {}, previousOutput {};
    float gate = 0.0f, gateOpenStep = 1.0f, gateCloseStep = 1.0f;

    // Level detector.
    float envelope = 0.0f, attackCoefficient = 1.0f, releaseCoefficient = 1.0f;
    float effectiveDriveDb = 0.0f;

    // Drive and level compensation, recomputed only when they can change (control rate while
    // the dynamics act: every controlInterval samples).
    static constexpr int controlInterval = 4;
    float driveGain = 0.0f;           // drive gain − 1 (the curve amount before the style's hardness)
    float activeCompensation = 1.0f;
    float otherCompensation = 1.0f;
    int controlCountdown = 0;
    bool controlValid = false;

    int samplesToUpdate = 0;
    bool skipping = true; // neutral and cleared: process() leaves the signal alone
};

} // namespace pm::sat
