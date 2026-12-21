// SPDX-License-Identifier: AGPL-3.0-or-later
// Copyright (C) 2026 JoseFrMunoz
// This file is part of P.Melodies. See LICENSE for the full license text.

#pragma once

#include "dsp/mod/EnvelopeFollower.h"

namespace pm::dsp::mod
{

/**
    Envelope generator triggered by audio (docs/dsp/saturacion.md, §13.3). Runs at the base sample
    rate, one sample of input level at a time (the peak of the loudest channel).

        level ─ peaks held 20 ms ─ dB ─ gate (threshold, 3 dB hysteresis) ─ stages ─ range ─ output

    - Gate: opens when the level goes above the threshold and closes when it falls 3 dB below it
      (§12, answer 9), so a sound hovering at the threshold does not trigger again and again.
      Peaks are held 20 ms so a low note does not close it between two half waves.
    - Stages: idle → delay → attack (to 1) → decay (to the sustain) → sustain while the gate is
      open. When the gate closes, at any of those stages: hold (stays where it is) → release (to 0).
    - Opening again during hold or release (or mid-attack) restarts from the current value: the
      attack resumes at the point of its curve that has that value, so nothing jumps (answer 9).
    - Slopes: attack, decay and release follow y = (e^(k·u) − 1) / (e^k − 1), u from 0 to 1 over
      the stage, k = 8 × slope. Slope 0 is a straight line; negative starts fast, positive slow.
    - Range: normal (0 … 1) or neutral sustain (the envelope minus the sustain level, so the
      sustain gives 0).

    No allocation after prepare().
*/
class EnvelopeGenerator
{
public:
    struct Settings
    {
        float thresholdDb = -24.0f;
        float delayMs = 0.0f;
        float attackMs = 8.0f;
        float decayMs = 120.0f;
        float sustain = 0.45f;
        float holdMs = 50.0f;
        float releaseMs = 300.0f;
        float attackSlope = 0.0f;
        float decaySlope = 0.0f;
        float releaseSlope = 0.0f;
        bool neutralSustain = false;
    };

    enum class Stage
    {
        idle,
        delay,
        attack,
        decay,
        sustain,
        hold,
        release
    };

    static constexpr float hysteresisDb = 3.0f;
    static constexpr double peakWindowMs = 20.0;
    static constexpr double sustainGlideMs = 5.0; // a sustain change while sustaining glides
    static constexpr float maxCurve = 8.0f;

    /** y = (e^(k·u) − 1) / (e^k − 1) for u in [0, 1]; the straight line for k near 0. */
    static float curve (float u, float k) noexcept;

    /** u such that curve (u, k) = y. */
    static float inverseCurve (float y, float k) noexcept;

    void prepare (double maxSampleRate);
    void setSampleRate (double baseRate) noexcept;
    void setSettings (const Settings& settings) noexcept;
    void reset() noexcept;

    /** One base-rate sample of input level (linear peak, ≥ 0). Returns the output. */
    float process (float peak) noexcept;

    /** Output: 0 … 1, or envelope − sustain with the neutral sustain range. */
    float getOutput() const noexcept { return settings.neutralSustain ? envelope - settings.sustain : envelope; }

    /** Envelope before the range (0 … 1). */
    float getEnvelope() const noexcept { return envelope; }
    Stage getStage() const noexcept { return stage; }

    /** How far the current stage has gone (0 … 1; 0 for the stages without a length). */
    float getStageProgress() const noexcept;

    bool isGateOpen() const noexcept { return gateOpen; }
    float getInputDb() const noexcept { return levelDb; }

    void copyStateFrom (const EnvelopeGenerator& other) noexcept;

private:
    int samplesFor (float milliseconds) const noexcept;
    void startAttack() noexcept;
    void startRelease() noexcept;

    double sampleRate = 44100.0;
    Settings settings;
    float sustainGlide = 1.0f;

    comp::SlidingMaximum peaks;
    float levelDb = floorDb;
    bool gateOpen = false;

    Stage stage = Stage::idle;
    float envelope = 0.0f;
    float position = 0.0f;   // u within attack, decay or release
    float step = 0.0f;       // u per sample
    int remaining = 0;       // samples left in delay or hold
    int stageLength = 1;     // samples of delay or hold, for the progress
    float releaseFrom = 0.0f;
};

} // namespace pm::dsp::mod
