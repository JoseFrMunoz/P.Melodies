// SPDX-License-Identifier: AGPL-3.0-or-later
// Copyright (C) 2026 JoseFrMunoz
// This file is part of P.Melodies. See LICENSE for the full license text.

#pragma once

#include "ui/components/Buttons.h"
#include "ui/components/HoldToggleButton.h"
#include "ui/sat/SatController.h"

#include <functional>
#include <memory>

namespace pm::ui
{

class SatDisplay;

/**
    Mini panel of a saturation band, at the top of its column where its name was (P.P.'s review
    of phase 3, 2026-12-21, in the style of the EQ's band panel):

        [2 · Amp crunch ⌄] [solo] [bypass]          [×]
        Drive 6,5 dB                       Nivel −1,0 dB

    - The style button selects the band and asks the page to open the grid of styles.
    - Solo (several bands at once, a click toggles it and holding it is momentary, as the card's)
      and bypass, to the right of the name. × removes the band.
    - Drive and level: double click to type them. The wheel over the panel changes the drive, as
      over the band.

    The display decides which band it shows: the one under the pointer, or the selected one. The
    pointer can move onto the panel (isHovered()) without it going away.
*/
class SatBandPopup final : public juce::Component, public juce::SettableTooltipClient
{
public:
    SatBandPopup (SatDisplay& display, SatController& controller);
    ~SatBandPopup() override;

    /** Shows `band` (hidden for -1) at the top left of `column`, inside `area` (display coordinates). */
    void update (int band, juce::Rectangle<float> column, juce::Rectangle<int> area);

    int getBand() const noexcept { return band; }

    /** The card, in the display's coordinates. */
    juce::Rectangle<int> getCardBoundsInParent() const { return cardArea.translated (getX(), getY()); }

    /** The pointer is over the panel. Kept up to date by a mouse listener. */
    bool isHovered() const noexcept { return hovered; }
    /** Called by the mouse listener; public so tests can move the pointer in and out. */
    void setHovered (bool isOver, juce::Point<float> positionInParent);
    /** Tells the display the pointer entered or left the panel (and where, in its coordinates). */
    std::function<void (bool isOver, juce::Point<float> positionInParent)> onHoverChanged;

    /** The style button was clicked (its band is already selected): open the grid under `anchor` (display coordinates). */
    std::function<void (juce::Rectangle<int> anchor)> onStyleClicked;

    /** Something changed from the panel: the display repaints (and, when a band went, chooses its band again). */
    std::function<void (bool bandRemoved)> onBandsChanged;

    /** Text of the value line, for tests: {drive, level}. */
    juce::StringArray getValueTexts() const { return { driveText, levelText }; }

    /** Where a value is written (local coordinates); double click there to type it. */
    juce::Rectangle<int> valueArea (param::SatField field) const;

    bool isTyping() const noexcept { return editor != nullptr; }
    void beginTyping (param::SatField field);
    void applyTyped (param::SatField field, const juce::String& text);

    // Controls, for tests.
    juce::Button& getStyleButton() noexcept;
    HoldToggleButton& getSoloButton() noexcept;
    IconButton& getBypassButton() noexcept { return bypass; }
    IconButton& getRemoveButton() noexcept { return remove; }

    static constexpr int minCardWidth = 200;
    static constexpr int cardHeight = 54;
    static constexpr float margin = 6.0f; // from the column's top left corner

    // Component
    void paint (juce::Graphics&) override;
    bool hitTest (int x, int y) override;
    void mouseDown (const juce::MouseEvent&) override;
    void mouseDoubleClick (const juce::MouseEvent&) override;
    void mouseWheelMove (const juce::MouseEvent&, const juce::MouseWheelDetails&) override;

private:
    class StyleButton;
    class SoloButton;
    class HoverTracker;

    void refreshContent();
    void layout();
    void finishTyping();

    SatDisplay& display;
    SatController& controller;
    int band = -1;

    std::unique_ptr<StyleButton> style;
    std::unique_ptr<SoloButton> solo;
    IconButton bypass;
    IconButton remove;

    std::unique_ptr<juce::TextEditor> editor;
    param::SatField typedField = param::SatField::drive;

    bool hovered = false;
    std::unique_ptr<HoverTracker> hoverTracker;

    // Placement, in display coordinates, and the card in local ones.
    float cardX = 0.0f, cardY = 0.0f;
    juce::Rectangle<int> cardArea;

    // Shown values.
    bool bypassed = false;
    juce::String driveText, levelText;
};

} // namespace pm::ui
