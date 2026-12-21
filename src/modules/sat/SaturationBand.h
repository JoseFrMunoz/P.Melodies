// SPDX-License-Identifier: AGPL-3.0-or-later
// Copyright (C) 2026 JoseFrMunoz
// This file is part of P.Melodies. See LICENSE for the full license text.

#pragma once

#include "dsp/eq/SvfCascade.h"
#include "dsp/sat/StyleShaper.h"
#include "modules/sat/SatModulation.h"
#include "modules/sat/SatParameters.h"
#include "modules/sat/ToneTables.h"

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
    - Modulation (§12, «Saturación: modulación»; docs/dsp/saturacion.md, §13): the module gives,
      before each process() call, an offset for each knob in its 0–1 scale, reached linearly
      over that call. It is added after the knob's 20 ms glide, so a fast envelope stays fast,
      and the result is kept inside the knob's range. The drive moves like the Dynamics (every
      few samples, added to it, 0–24 dB); its level compensation and the style colour follow the
      knob, as with the Dynamics (answer 1). A modulated tone knob takes its filters from the
      precomputed tables. Without modulation every computation is the same as before.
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
    bool isNeutral() const noexcept { return target.isNeutral() && isSettled() && ! modulated; }

    /** Drive the band is at right now, including the dynamics (dB), for the display. */
    float getEffectiveDriveDb() const noexcept { return effectiveDriveDb; }

    /** Tone filters for modulated tone knobs, at this band's rate (base rate × 2^factorIndex). */
    void setToneTables (const ToneTables* tables, int factorIndex) noexcept;

    /**
        Modulation for the next process() call: which knobs are modulated, and their offsets (in
        the knob's 0–1 scale) at the end of the call, reached linearly over numSamples. A knob
        that stops being modulated glides back to its offset 0 the same way.
    */
    void setModulation (const std::array<bool, mod::numBandTargets>& modulatedKnobs,
                        const std::array<float, mod::numBandTargets>& endOffsets, int numSamples) noexcept;

    /** True while some knob is modulated or returning from a modulation. */
    bool isModulated() const noexcept { return modulated; }

    /** Width of each knob's range in its own unit (dB, 0–1, or natural log of Hz for Frec. FB). */
    static float knobSpan (mod::BandTarget target) noexcept;

    /** Tone filter types: low shelf, bell, high shelf, bell. */
    static dsp::eq::FilterType toneType (int index) noexcept;

private:
    using LinearSmoother = juce::SmoothedValue<float, juce::ValueSmoothingTypes::Linear>;

    struct ToneFilter
    {
        dsp::eq::SvfCascade cascade;
        float appliedDb = 0.0f;
        bool active = false;
        bool fromTable = false; // designed from the tables (modulated): redesign exactly when it stops
    };

    bool isSettled() const noexcept;
    void clearState() noexcept;
    void updateBlockRate (int rampSamples) noexcept;
    void updateFeedbackFilter() noexcept;
    void updateFeedbackFilter (float logHz) noexcept;
    bool isTargetModulated (mod::BandTarget t) const noexcept { return targetModulated[(size_t) t]; }
    float offset (mod::BandTarget t) const noexcept { return modOffset[(size_t) t]; }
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

    // Modulation (knob 0–1 scale): the offset now and its step per sample.
    std::array<float, mod::numBandTargets> modOffset {};
    std::array<float, mod::numBandTargets> modStep {};
    std::array<float, mod::numBandTargets> modEnd {};
    std::array<bool, mod::numBandTargets> targetModulated {}; // modulated, or returning to 0
    std::array<bool, mod::numBandTargets> modActive {};       // a slot reaches it
    int modRemaining = 0;
    bool modulated = false;
    bool feedbackFromModulation = false; // the feedback filter was last set with a modulation
    const ToneTables* toneTables = nullptr;
    int toneFactorIndex = 0;
};

} // namespace pm::sat
