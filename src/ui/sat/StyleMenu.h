// SPDX-License-Identifier: AGPL-3.0-or-later
// Copyright (C) 2026 JoseFrMunoz
// This file is part of P.Melodies. See LICENSE for the full license text.

#pragma once

#include "dsp/sat/SaturationStyles.h"

#include <juce_gui_basics/juce_gui_basics.h>

#include <functional>

namespace pm::ui
{

/** Name of a style's family ("Válvula") and of the style within it ("Cálida"). */
juce::String styleFamilyName (dsp::sat::Family family);
juce::String styleVariantName (dsp::sat::Style style);

/**
    The style selector of a saturation band, open (design 03b): the six families in a 3 × 2
    grid, each with its variants underneath; the current style is highlighted. A click chooses;
    Esc or a click outside closes it (the panel handles the outside).
*/
class StyleMenu final : public juce::Component
{
public:
    StyleMenu();

    void setSelected (dsp::sat::Style style);
    dsp::sat::Style getSelected() const noexcept { return selected; }

    std::function<void (dsp::sat::Style)> onChoose;
    std::function<void()> onClose;

    juce::Rectangle<int> getPreferredBounds() const;
    juce::Rectangle<float> itemBounds (dsp::sat::Style style) const;
    int styleAt (juce::Point<float> position) const;

    void paint (juce::Graphics&) override;
    void mouseMove (const juce::MouseEvent&) override;
    void mouseExit (const juce::MouseEvent&) override;
    void mouseUp (const juce::MouseEvent&) override;
    bool keyPressed (const juce::KeyPress&) override;
    std::unique_ptr<juce::AccessibilityHandler> createAccessibilityHandler() override;

    static constexpr int columnWidth = 136;
    static constexpr int padding = 16;
    static constexpr int titleHeight = 20;
    static constexpr int itemHeight = 25;
    static constexpr int rowGap = 12;

private:
    dsp::sat::Style selected = dsp::sat::defaultStyle;
    int hovered = -1;
};

} // namespace pm::ui
