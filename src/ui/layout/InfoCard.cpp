// SPDX-License-Identifier: AGPL-3.0-or-later
// Copyright (C) 2026 JoseFrMunoz
// This file is part of P.Melodies. See LICENSE for the full license text.

#include "ui/layout/InfoCard.h"

#include "ui/ModuleHelp.h"
#include "ui/ModuleInfo.h"
#include "ui/theme/LookAndFeel.h"

namespace pm::ui
{

namespace
{
constexpr int cardWidth = 640;
constexpr int titleHeight = 52;
constexpr int textPadding = 22;
} // namespace

/** The text of the card, laid out as one attributed string (the viewport scrolls it). */
class InfoCard::Text final : public juce::Component
{
public:
    explicit Text (ModuleId id) : module (id) { setInterceptsMouseClicks (false, false); }

    juce::AttributedString make() const
    {
        const auto& theme = themeOf (*this);
        const auto& c = theme.colours;
        const auto& help = moduleHelp (module);
        const auto body = theme.ui (12.5f), strong = theme.ui (12.5f, Weight::semiBold);

        juce::AttributedString s;
        s.setLineSpacing (3.0f);
        s.setWordWrap (juce::AttributedString::byWord);
        s.append (help.intro + "\n", theme.ui (13.0f), c.text);
        for (const auto& entry : help.entries)
        {
            s.append ("\n", theme.ui (entry.isOption ? 4.0f : 8.0f), c.text);
            const auto lead = entry.isOption ? juce::String (juce::CharPointer_UTF8 ("     \xe2\x80\xa2 ")) : juce::String();
            s.append (lead + entry.name + (entry.text.isEmpty() ? juce::String() : juce::String (": ")), strong,
                      entry.isOption ? c.textSecondary : c.text);
            s.append (entry.text, body, c.textSecondary);
        }
        return s;
    }

    int heightFor (int width) const
    {
        juce::TextLayout layout;
        layout.createLayout (make(), (float) width);
        return (int) std::ceil (layout.getHeight());
    }

    void paint (juce::Graphics& g) override
    {
        juce::TextLayout layout;
        layout.createLayout (make(), (float) getWidth());
        layout.draw (g, getLocalBounds().toFloat());
    }

    ModuleId module;
};

InfoCard::InfoCard (ModuleId id) : module (id)
{
    setTitle (juce::String (juce::CharPointer_UTF8 ("Informaci\xc3\xb3n: ")) + moduleInfo (id).title);
    setWantsKeyboardFocus (true);

    text = std::make_unique<Text> (id);
    viewport.setViewedComponent (text.get(), false);
    viewport.setScrollBarsShown (true, false);
    viewport.setScrollBarThickness (8);
    addAndMakeVisible (viewport);

    closeButton.setTooltip (juce::String (juce::CharPointer_UTF8 ("Cerrar\nTambi\xc3\xa9n con Esc o con un clic fuera.")));
    closeButton.onClick = [this] { close(); };
    addAndMakeVisible (closeButton);
}

InfoCard::~InfoCard() = default;

juce::Rectangle<int> InfoCard::card() const
{
    return getLocalBounds().reduced (14).withSizeKeepingCentre (juce::jmin (cardWidth, getWidth() - 28), getHeight() - 28);
}

int InfoCard::getTextHeight() const { return text->getHeight(); }

void InfoCard::resized()
{
    const auto box = card();
    closeButton.setBounds (juce::Rectangle<int> (28, 28).withCentre ({ box.getRight() - 26, box.getY() + titleHeight / 2 }));
    viewport.setBounds (box.withTrimmedTop (titleHeight + 1).reduced (textPadding, 12).withTrimmedRight (-textPadding + 6));
    const auto width = viewport.getWidth() - viewport.getScrollBarThickness() - (textPadding - 6);
    text->setSize (width, text->heightFor (width) + 6);
}

void InfoCard::paint (juce::Graphics& g)
{
    const auto& theme = themeOf (*this);
    const auto& c = theme.colours;
    g.fillAll (c.backdrop);

    const auto box = card();
    juce::DropShadow (c.shadow, 24, { 0, 8 }).drawForRectangle (g, box);
    g.setColour (c.panelRaised);
    g.fillRoundedRectangle (box.toFloat(), theme.metrics.radiusPanel);
    g.setColour (c.border);
    g.drawRoundedRectangle (box.toFloat().reduced (0.5f), theme.metrics.radiusPanel, 1.0f);
    g.fillRect (box.getX(), box.getY() + titleHeight, box.getWidth(), 1);

    auto title = box.withHeight (titleHeight).withTrimmedLeft (20);
    g.setColour (theme.moduleColour (module));
    g.fillRoundedRectangle (juce::Rectangle<float> (10.0f, 10.0f).withCentre ({ (float) title.getX() + 5.0f, (float) title.getCentreY() }), 3.0f);
    title.removeFromLeft (20);
    g.setColour (c.text);
    g.setFont (theme.display (16.0f));
    g.drawText (moduleInfo (module).title, title, juce::Justification::centredLeft, false);
}

void InfoCard::mouseDown (const juce::MouseEvent& e)
{
    if (! card().contains (e.getPosition()))
        close();
}

bool InfoCard::keyPressed (const juce::KeyPress& key)
{
    if (key == juce::KeyPress::escapeKey)
    {
        close();
        return true;
    }
    return false;
}

void InfoCard::close()
{
    if (onClose)
        onClose();
}

} // namespace pm::ui
