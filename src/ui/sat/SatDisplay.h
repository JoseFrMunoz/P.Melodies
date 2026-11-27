// SPDX-License-Identifier: AGPL-3.0-or-later
// Copyright (C) 2026 JoseFrMunoz
// This file is part of P.Melodies. See LICENSE for the full license text.

#pragma once

#include "ui/eq/SpectrumAnalyser.h"
#include "ui/sat/SatController.h"

#include <juce_gui_basics/juce_gui_basics.h>

#include <memory>

namespace pm::ui
{

/**
    The saturation's band display (design 03):

    - Frequency on a logarithmic axis from 20 Hz to 20 kHz, with the output spectrum faintly in the
      background.
    - Each band is a column: its number and style, its drive as a copper fill growing from the
      bottom, and its level line. The selected band is highlighted and has a handle on its line.
    - Crossovers are copper lines with their frequency in a pill at the bottom.

    Interaction (answers 6 and 9 of §12):
    - Click a band to select it. Drag up or down inside it: drive (Ctrl or Shift: fine). Wheel:
      drive in 0.5 dB steps (Shift: 0.1 dB).
    - Drag the handle of the selected band's line: level.
    - Drag a crossover (line or pill) sideways; double click its pill to type the frequency.
    - Hover a band's name: a × removes it. Supr removes the selected band.
*/
class SatDisplay final : public juce::Component, public juce::SettableTooltipClient
{
public:
    explicit SatDisplay (SatController& controller);
    ~SatDisplay() override;

    /** 30 times a second while visible: spectrum and changes made elsewhere. */
    void refresh();

    // Geometry (public for tests).
    float xForFrequency (double hz) const noexcept;
    double frequencyForX (float x) const noexcept;
    juce::Rectangle<float> bandArea (int band) const;
    int bandAt (juce::Point<float> position) const;
    int crossoverAt (juce::Point<float> position) const;
    juce::Rectangle<float> crossoverPill (int crossover) const;
    juce::Rectangle<float> removeButton (int band) const;
    juce::Point<float> levelHandle (int band) const;
    float yForLevel (float db) const noexcept;
    float levelForY (float y) const noexcept;
    float driveFillHeight (float driveDb) const noexcept;

    // Gestures (public so tests can run them without synthesising mouse events).
    static constexpr float pixelsForFullDrive = 200.0f;
    static constexpr float wheelStepDb = 0.5f;
    static constexpr float fineWheelStepDb = 0.1f;
    void wheel (int band, float delta, bool fine);
    bool isTypingCrossover() const noexcept { return crossoverEditor != nullptr; }
    void beginTypingCrossover (int crossover);
    void applyTypedCrossover (int crossover, const juce::String& text);

    void paint (juce::Graphics&) override;
    void resized() override;
    void mouseMove (const juce::MouseEvent&) override;
    void mouseExit (const juce::MouseEvent&) override;
    void mouseDown (const juce::MouseEvent&) override;
    void mouseDrag (const juce::MouseEvent&) override;
    void mouseUp (const juce::MouseEvent&) override;
    void mouseDoubleClick (const juce::MouseEvent&) override;
    void mouseWheelMove (const juce::MouseEvent&, const juce::MouseWheelDetails&) override;
    bool keyPressed (const juce::KeyPress&) override;
    void lookAndFeelChanged() override { repaint(); }

private:
    enum class Drag
    {
        none,
        drive,
        level,
        crossover
    };

    void finishTypingCrossover();

    SatController& controller;
    SpectrumAnalyser analyser;

    Drag drag = Drag::none;
    int dragTarget = -1;
    float dragStartY = 0.0f;
    float dragStartValue = 0.0f;
    float lastDragY = 0.0f;

    int hoveredBand = -1;
    int hoveredCrossover = -1;
    bool hoveringRemove = false;

    std::unique_ptr<juce::TextEditor> crossoverEditor;
    int typedCrossover = -1;

    // What the last paint showed, to repaint only on changes.
    juce::String shownState;
};

} // namespace pm::ui
