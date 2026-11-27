// SPDX-License-Identifier: AGPL-3.0-or-later
// Copyright (C) 2026 JoseFrMunoz
// This file is part of P.Melodies. See LICENSE for the full license text.

#include "ui/sat/StyleMenu.h"

#include "ui/theme/LookAndFeel.h"

#include <array>

namespace pm::ui
{

namespace
{
using dsp::sat::Family;
using dsp::sat::Style;

juce::String text (const char* utf8) { return juce::String (juce::CharPointer_UTF8 (utf8)); }

/** Families in the order of the grid: first row tape, tube, transformer; second soft, clipper, amp. */
constexpr std::array<Family, dsp::sat::numFamilies> gridOrder { Family::tape, Family::tube, Family::transformer,
                                                                 Family::soft, Family::clipper, Family::amp };

int firstStyleOf (Family family)
{
    for (int s = 0; s < dsp::sat::numStyles; ++s)
        if (dsp::sat::familyOf ((Style) s) == family)
            return s;
    return 0;
}

int maxVariantsInRow (int row)
{
    auto most = 0;
    for (int column = 0; column < 3; ++column)
    {
        const auto family = gridOrder[(size_t) (row * 3 + column)];
        auto count = 0;
        for (int s = 0; s < dsp::sat::numStyles; ++s)
            count += dsp::sat::familyOf ((Style) s) == family ? 1 : 0;
        most = juce::jmax (most, count);
    }
    return most;
}

int rowTop (int row)
{
    return StyleMenu::padding
           + (row == 0 ? 0 : StyleMenu::titleHeight + maxVariantsInRow (0) * StyleMenu::itemHeight + StyleMenu::rowGap);
}
} // namespace

juce::String styleFamilyName (Family family)
{
    switch (family)
    {
        case Family::tape:        return "Cinta";
        case Family::tube:        return text ("V\xc3\xa1lvula");
        case Family::transformer: return "Transformador";
        case Family::soft:        return "Suave";
        case Family::clipper:     return "Clipper";
        case Family::amp:         return "Amp";
    }
    return {};
}

juce::String styleVariantName (Style style)
{
    switch (style)
    {
        case Style::tapeClean:        return "Limpia";
        case Style::tapeWarm:         return text ("C\xc3\xa1lida");
        case Style::tapeSaturated:    return "Saturada";
        case Style::tubeClean:        return "Limpia";
        case Style::tubeWarm:         return text ("C\xc3\xa1lida");
        case Style::tubeSaturated:    return "Saturada";
        case Style::transformerSoft:  return "Suave";
        case Style::transformerThick: return "Grueso";
        case Style::softSubtle:       return "Sutil";
        case Style::softSmooth:       return "Suave";
        case Style::softStrong:       return "Fuerte";
        case Style::clipperSoft:      return "Suave";
        case Style::clipperHard:      return "Duro";
        case Style::ampClean:         return "Limpio";
        case Style::ampCrunch:        return "Crunch";
    }
    return {};
}

StyleMenu::StyleMenu()
{
    setTitle ("Estilos");
    setWantsKeyboardFocus (true);
    setSize (getPreferredBounds().getWidth(), getPreferredBounds().getHeight());
}

void StyleMenu::setSelected (Style style)
{
    selected = style;
    repaint();
}

juce::Rectangle<int> StyleMenu::getPreferredBounds() const
{
    const auto height = rowTop (1) + titleHeight + maxVariantsInRow (1) * itemHeight + padding;
    return { 0, 0, 2 * padding + 3 * columnWidth, height };
}

juce::Rectangle<float> StyleMenu::itemBounds (Style style) const
{
    const auto family = dsp::sat::familyOf (style);
    for (size_t i = 0; i < gridOrder.size(); ++i)
        if (gridOrder[i] == family)
        {
            const auto row = (int) i / 3, column = (int) i % 3;
            const auto index = (int) style - firstStyleOf (family);
            return { (float) (padding + column * columnWidth) - 6.0f, (float) (rowTop (row) + titleHeight + index * itemHeight),
                     (float) columnWidth - 12.0f, (float) itemHeight - 2.0f };
        }
    return {};
}

int StyleMenu::styleAt (juce::Point<float> position) const
{
    for (int s = 0; s < dsp::sat::numStyles; ++s)
        if (itemBounds ((Style) s).contains (position))
            return s;
    return -1;
}

void StyleMenu::paint (juce::Graphics& g)
{
    const auto& theme = themeOf (*this);
    const auto& c = theme.colours;
    const auto copper = theme.moduleColour (ModuleId::saturation);
    const auto bounds = getLocalBounds().toFloat();

    g.setColour (juce::Colours::black.withAlpha (0.35f));
    g.fillRoundedRectangle (bounds.translated (0.0f, 4.0f), 10.0f);
    g.setColour (c.elevated);
    g.fillRoundedRectangle (bounds, 10.0f);
    g.setColour (c.border);
    g.drawRoundedRectangle (bounds.reduced (0.5f), 10.0f, 1.0f);

    for (size_t i = 0; i < gridOrder.size(); ++i)
    {
        const auto row = (int) i / 3, column = (int) i % 3;
        g.setColour (c.textMuted);
        g.setFont (theme.label());
        // Written out: toUpperCase() leaves accented letters as they are ("VáLVULA").
        const auto title = gridOrder[i] == Family::tube ? text ("V\xc3\x81LVULA") : styleFamilyName (gridOrder[i]).toUpperCase();
        g.drawText (title, padding + column * columnWidth, rowTop (row), columnWidth,
                    titleHeight - 4, juce::Justification::centredLeft, false);
    }

    for (int s = 0; s < dsp::sat::numStyles; ++s)
    {
        const auto style = (Style) s;
        const auto item = itemBounds (style);
        const auto isSelected = style == selected;
        if (isSelected)
        {
            g.setColour (copper.withAlpha (0.25f));
            g.fillRoundedRectangle (item, 5.0f);
        }
        else if (s == hovered)
        {
            g.setColour (c.elevatedHigh);
            g.fillRoundedRectangle (item, 5.0f);
        }
        g.setColour (isSelected ? copper.interpolatedWith (c.text, 0.35f) : c.textSecondary);
        g.setFont (theme.ui (13.0f));
        g.drawText (styleVariantName (style), item.withTrimmedLeft (6.0f), juce::Justification::centredLeft, false);
    }
}

void StyleMenu::mouseMove (const juce::MouseEvent& e)
{
    const auto s = styleAt (e.position);
    setMouseCursor (s >= 0 ? juce::MouseCursor::PointingHandCursor : juce::MouseCursor::NormalCursor);
    if (s != hovered)
    {
        hovered = s;
        repaint();
    }
}

void StyleMenu::mouseExit (const juce::MouseEvent&)
{
    hovered = -1;
    repaint();
}

void StyleMenu::mouseUp (const juce::MouseEvent& e)
{
    if (const auto s = styleAt (e.position); s >= 0 && onChoose)
        onChoose ((Style) s);
}

bool StyleMenu::keyPressed (const juce::KeyPress& key)
{
    if (key == juce::KeyPress::escapeKey && onClose)
    {
        onClose();
        return true;
    }
    return false;
}

std::unique_ptr<juce::AccessibilityHandler> StyleMenu::createAccessibilityHandler()
{
    return std::make_unique<juce::AccessibilityHandler> (*this, juce::AccessibilityRole::list);
}

} // namespace pm::ui
