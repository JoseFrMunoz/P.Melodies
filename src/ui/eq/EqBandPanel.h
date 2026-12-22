// SPDX-License-Identifier: AGPL-3.0-or-later
// Copyright (C) 2026 JoseFrMunoz
// This file is part of P.Melodies. See LICENSE for the full license text.

#pragma once

#include "ui/components/Buttons.h"
#include "ui/components/Knob.h"
#include "ui/eq/EqController.h"
#include "ui/theme/Theme.h"

#include <array>
#include <memory>

namespace pm::ui
{

/** The eight band shapes as icons, one selected (".shape" buttons in the design). */
class ShapeSelector final : public juce::Component, public juce::SettableTooltipClient
{
public:
    ShapeSelector();

    void setSelected (int typeIndex);
    int getSelected() const noexcept { return selected; }

    /** Colour of the selected shape (the band's colour). */
    void setAccentColour (juce::Colour colour);
    juce::Colour getAccentColour() const noexcept { return accent; }
    std::function<void (int)> onChange;

    static constexpr int buttonSize = 28;
    juce::Rectangle<int> getPreferredBounds() const { return { 0, 0, 8 * buttonSize + 7 * 2 + 4, buttonSize + 4 }; }

    void paint (juce::Graphics&) override;
    void mouseMove (const juce::MouseEvent&) override;
    void mouseExit (const juce::MouseEvent&) override;
    void mouseDown (const juce::MouseEvent&) override;
    std::unique_ptr<juce::AccessibilityHandler> createAccessibilityHandler() override;

private:
    juce::Rectangle<float> buttonBounds (int index) const;
    int buttonAt (juce::Point<float> position) const;

    int selected = 0;
    int hovered = -1;
    juce::Colour accent { 0xffd4af37 };
};

/**
    Character of a band (Clean, Subtle or Warm; P.P., 2026-12-22). A click moves to the next one
    (Clean, Subtle, Warm, Clean…), so it fits in the mini panel. Subtle and Warm show in red,
    softer and stronger, like the zone in the graph.
*/
class CharacterButton final : public juce::Button
{
public:
    CharacterButton();

    void setCharacter (eq::Character character);
    eq::Character getCharacter() const noexcept { return character; }

    /** Called with the next character on a click. */
    std::function<void (eq::Character)> onChange;

    /** Width for the longest name at this theme's font. */
    static int preferredWidth (const Theme& theme);

    void paintButton (juce::Graphics&, bool isMouseOver, bool isButtonDown) override;
    void clicked() override;

private:
    eq::Character character = eq::Character::clean;
};

/** Strength of a band's red tint, from 0 (Clean or no saturation) to about 1.5 (Warm, strong boost). */
float characterTint (const eq::BandParameters& band) noexcept;

/**
    Editor of the selected band, under the display (design 01): number and name, shape, the
    frequency, gain, Q and slope knobs (those that do not apply are disabled), the character,
    Solo, Bypass and delete. With no band selected it shows how to create one.
*/
class EqBandPanel final : public juce::Component
{
public:
    explicit EqBandPanel (EqController& controller);

    /** Follows the selected band (and changes made from the host). */
    void refresh();

    // For tests.
    int getBand() const noexcept { return band; }
    Knob* getKnob (param::EqField field) const;
    ShapeSelector& getShapeSelector() noexcept { return shapes; }
    PillButton& getSoloButton() noexcept { return solo; }
    CharacterButton& getCharacterButton() noexcept { return character; }
    PillButton& getBypassButton() noexcept { return bypass; }
    IconButton& getDeleteButton() noexcept { return remove; }

    void paint (juce::Graphics&) override;
    void resized() override;
    void lookAndFeelChanged() override;

private:
    void rebuild();
    void updateEnablement();

    EqController& controller;
    int band = -1;
    int shownType = -1;

    ShapeSelector shapes;
    std::unique_ptr<Knob> frequency, gain, q, slope;
    CharacterButton character;
    juce::Rectangle<int> characterLabel;
    PillButton solo, bypass;
    IconButton remove;
    juce::Rectangle<int> titleArea, separator;
};

} // namespace pm::ui
