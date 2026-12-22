// SPDX-License-Identifier: AGPL-3.0-or-later
// Copyright (C) 2026 JoseFrMunoz
// This file is part of P.Melodies. See LICENSE for the full license text.

#pragma once

#include "dsp/dist/DistortionCurves.h"
#include "dsp/dist/DistortionScope.h"

#include <juce_audio_processors/juce_audio_processors.h>

#include <memory>
#include <vector>

namespace pm::ui
{

/**
    The six mode cards of design 04: an icon of the curve and the name, the selected one in the
    module's colour. Bound to the mode parameter. Each card has its help text as the tooltip.
*/
class DistModeCards final : public juce::Component, public juce::TooltipClient
{
public:
    DistModeCards();

    void attachTo (juce::RangedAudioParameter& parameter);

    void setSelectedIndex (int index, juce::NotificationType notification = juce::sendNotificationSync);
    int getSelectedIndex() const noexcept { return selected; }
    int getNumCards() const noexcept { return dsp::dist::numModes; }

    void setAccentColour (juce::Colour colour);

    /** Bounds of a card, for tests. */
    juce::Rectangle<float> getCardBounds (int index) const;

    /** The icon of a mode in its 40 × 30 design box. */
    static juce::Path iconOf (int mode);

    static constexpr float gap = 8.0f;

    juce::String getTooltip() override;
    void paint (juce::Graphics&) override;
    void mouseMove (const juce::MouseEvent&) override;
    void mouseExit (const juce::MouseEvent&) override;
    void mouseDown (const juce::MouseEvent&) override;
    void lookAndFeelChanged() override { repaint(); }
    std::unique_ptr<juce::AccessibilityHandler> createAccessibilityHandler() override;

private:
    int cardAt (juce::Point<float> position) const;

    juce::StringArray names, help;
    juce::Colour accent;
    int selected = 0;
    int hovered = -1;
    std::unique_ptr<juce::ParameterAttachment> attachment;
};

/**
    Transfer curve of the distortion (answer 9): input sample (horizontal, −1 … +1 = 0 dBFS)
    against what the mode makes of it with the drive applied (vertical). It uses the same curve
    functions as the audio, so the steps of the Bitcrusher, the V of the Rectificador and the
    folds of the Foldback are what is heard. Downsample acts in time: its curve is the clip it
    does before holding, with a note pointing at the waveform.
*/
class DistCurveView final : public juce::Component, public juce::SettableTooltipClient
{
public:
    DistCurveView();

    void setCurve (dsp::dist::Mode mode, float driveDb, float bits);
    void setAccentColour (juce::Colour colour);

    dsp::dist::Mode getMode() const noexcept { return mode; }

    /** Output of the curve for an input sample, as drawn. */
    float outputFor (float input) const noexcept;

    /** Position of an input sample on the curve, in this component. */
    juce::Point<float> pointFor (float input) const noexcept;

    /** The curve as drawn, from −1 to +1 of input. */
    juce::Path makeCurvePath() const;

    /** "Actúa en el tiempo: mira la forma de onda" for Downsample, empty otherwise. */
    juce::String note() const;

    void paint (juce::Graphics&) override;

private:
    juce::Rectangle<float> plotArea() const noexcept;

    dsp::dist::Mode mode = dsp::dist::Mode::hardClip;
    float gain = 1.0f;
    float step = 0.0f;
    juce::Colour accent;
};

/**
    The real waveform (answer 9): the module input dashed and its output solid, about 20 ms from
    a rising zero crossing of the input, so a steady tone stands still. Both share one vertical
    scale that zooms to their peak. While the input is silent the last picture stays.

    The frames come from the distortion that is heard, through a lock-free FIFO: push() is called
    from the interface timer with what it took from it.
*/
class DistWaveView final : public juce::Component, public juce::SettableTooltipClient
{
public:
    static constexpr double windowSeconds = 0.020;
    static constexpr float silenceLevel = 1.0e-3f; // −60 dBFS: below this the picture freezes

    DistWaveView();

    /** Sample rate of the frames; resizes the history if it changed (message thread). */
    void setSampleRate (double rate);

    /** New frames, oldest first. Updates the picture unless they are silent. */
    void push (const dsp::dist::ScopeFrame* frames, int count);

    /** Forgets everything (stale frames, the frozen picture). */
    void clear();

    void setAccentColour (juce::Colour colour);

    /** The picture now: input and output, aligned, starting at the trigger. */
    const std::vector<float>& getShownInput() const noexcept { return shownInput; }
    const std::vector<float>& getShownOutput() const noexcept { return shownOutput; }

    /** Whether the picture starts at a rising zero crossing of the input. */
    bool isTriggered() const noexcept { return triggered; }

    /** The peak the vertical scale shows (full height = ± this). */
    float getScale() const noexcept { return scale; }

    int getWindowSamples() const noexcept { return windowSamples; }

    void paint (juce::Graphics&) override;

private:
    void takePicture (int endAge);
    juce::Path makePath (const std::vector<float>& samples, juce::Rectangle<float> area) const;

    double sampleRate = 0.0;
    int windowSamples = 0;
    std::vector<dsp::dist::ScopeFrame> history; // ring
    int newest = -1;
    int stored = 0;

    std::vector<float> shownInput, shownOutput;
    bool triggered = false;
    float scale = 1.0f;
    juce::Colour accent;
};

} // namespace pm::ui
