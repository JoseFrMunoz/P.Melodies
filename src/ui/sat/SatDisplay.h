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
    - Crossovers are copper lines (P.P.'s review, 2026-12-21, after Saturn 2): a slope button in
      the middle of each line and the frequency in small type at the bottom, next to the line.

    Interaction (answers 6 and 9 of §12):
    - Click a band to select it. Drag up or down inside it: drive (Ctrl or Shift: fine). Wheel:
      drive in 0.5 dB steps (Shift: 0.1 dB).
    - Drag the handle of the selected band's line: level.
    - Drag a crossover (line or frequency) sideways; double click it to type the frequency.
    - Slope button: a click opens the four slopes, the wheel steps through them.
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
    juce::Rectangle<float> crossoverLabel (int crossover) const;
    juce::Rectangle<float> slopeButton (int crossover) const;
    int slopeButtonAt (juce::Point<float> position) const;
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

    /** Slope of a crossover one step steeper (steps > 0) or gentler, as the wheel does. */
    void stepSlope (int crossover, int steps);
    /** The menu a click on a slope button opens, and what choosing an item does (public for tests). */
    juce::PopupMenu buildSlopeMenu (int crossover) const;
    void handleSlopeMenuResult (int crossover, int result);
    bool isSlopeMenuOpen() const noexcept { return slopeMenuCrossover >= 0; }

    juce::String getTooltip() override;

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
    float dragOffsetX = 0.0f; // from the pointer to the crossover line, so grabbing its frequency does not make it jump

    int hoveredBand = -1;
    int hoveredCrossover = -1;
    int hoveredSlope = -1;
    bool hoveringRemove = false;

    // A press on a slope button: a click opens its menu, a sideways drag moves the crossover.
    int pressedSlope = -1;
    float pressX = 0.0f;
    int slopeMenuCrossover = -1;
    void openSlopeMenu (int crossover);

    std::unique_ptr<juce::TextEditor> crossoverEditor;
    int typedCrossover = -1;

    // What the last paint showed, to repaint only on changes.
    juce::String shownState;
};

} // namespace pm::ui
