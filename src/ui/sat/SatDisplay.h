// SPDX-License-Identifier: AGPL-3.0-or-later
// Copyright (C) 2026 JoseFrMunoz
// This file is part of P.Melodies. See LICENSE for the full license text.

#pragma once

#include "ui/eq/SpectrumAnalyser.h"
#include "ui/sat/SatController.h"

#include <juce_gui_basics/juce_gui_basics.h>

#include <array>
#include <functional>
#include <memory>

namespace pm::ui
{

class SatBandPopup;

/**
    The saturation's band display (design 03):

    - Frequency on a logarithmic axis from 20 Hz to 20 kHz, with the output spectrum faintly in the
      background.
    - Each band is a column: its number and style, its drive as a copper fill growing from the
      bottom, and its level line. The selected band is highlighted and has a handle on its line.
    - The band under the pointer (or the selected one) shows its mini panel at the top, where its
      name was: style, solo, bypass, × and its values (SatBandPopup, P.P.'s review, 2026-12-21).
    - Crossovers are copper lines (P.P.'s review, 2026-12-21, after Saturn 2): a slope button in
      the middle of each line and the frequency in small type at the bottom, next to the line.

    Interaction (answers 6 and 9 of §12):
    - Click a band to select it. Drag up or down inside it: drive (Ctrl or Shift: fine). Wheel:
      drive in 0.5 dB steps (Shift: 0.1 dB). Double click: a new band splits it right there.
    - Drag the handle of the selected band's line: level.
    - Drag a crossover (line or frequency) sideways; double click it to type the frequency.
    - Slope button: a click opens the four slopes, the wheel steps through them.
    - The × of the mini panel removes its band; Supr removes the selected band.

    Modulation (designs 08): a modulated crossover shows the range it moves in and where it is
    now, with a dot that opens its connections; a modulated level shows where it is taken now in
    the source's colour, while the white line stays at its knob. A right click on a crossover
    offers to modulate it.
*/
class SatDisplay final : public juce::Component, public juce::SettableTooltipClient
{
public:
    explicit SatDisplay (SatController& controller);
    ~SatDisplay() override;

    /** What the modulation does to the crossovers and the levels (set by the page 30 times a second). */
    struct Modulation
    {
        std::array<bool, sat::maxBands - 1> crossoverConnected {};
        std::array<double, sat::maxBands - 1> crossoverLowHz {}, crossoverHighHz {}, crossoverNowHz {}; // now: 0 = not running
        std::array<juce::Colour, sat::maxBands - 1> crossoverColour {};
        std::array<bool, sat::maxBands> levelConnected {};
        std::array<float, sat::maxBands> levelNowDb {}; // below −100: not running
        std::array<juce::Colour, sat::maxBands> levelColour {};

        bool operator== (const Modulation&) const = default;
    };

    void setModulation (const Modulation& newModulation);
    const Modulation& getModulation() const noexcept { return modulation; }

    /** Right click on a crossover (line, frequency or slope button). */
    std::function<void (int crossover)> onCrossoverPopupMenu;

    /** Click on the dot of a modulated crossover. */
    std::function<void (int crossover)> onCrossoverModulationClicked;

    /** The dot of a modulated crossover, at the top of its line. */
    juce::Rectangle<float> crossoverModulationDot (int crossover) const;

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

    /** The mini panel, and the band it shows: under the pointer, being dragged, or the selected one. */
    SatBandPopup& getPopup() noexcept { return *popup; }
    int popupBand() const;
    void updatePopup();

    /** The mini panel's style button was clicked: open the grid of styles under `anchor` (display coordinates). */
    std::function<void (juce::Rectangle<int> anchor)> onStyleMenuRequested;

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

    // A press on a slope button: a click opens its menu, a sideways drag moves the crossover.
    int pressedSlope = -1;
    float pressX = 0.0f;
    int slopeMenuCrossover = -1;
    void openSlopeMenu (int crossover);

    std::unique_ptr<SatBandPopup> popup;

    std::unique_ptr<juce::TextEditor> crossoverEditor;
    int typedCrossover = -1;

    Modulation modulation;

    // What the last paint showed, to repaint only on changes.
    juce::String shownState;
};

} // namespace pm::ui
