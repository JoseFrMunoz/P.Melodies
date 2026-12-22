// SPDX-License-Identifier: AGPL-3.0-or-later
// Copyright (C) 2026 JoseFrMunoz
// This file is part of P.Melodies. See LICENSE for the full license text.

#include "ui/eq/EqBandPanel.h"

#include "core/ValueFormat.h"
#include "dsp/eq/EqCharacter.h"
#include "ui/theme/LookAndFeel.h"

namespace pm::ui
{

using dsp::eq::FilterType;
using param::EqField;

namespace
{
juce::String text (const char* utf8) { return juce::String (juce::CharPointer_UTF8 (utf8)); }
} // namespace

//==============================================================================
ShapeSelector::ShapeSelector()
{
    setTitle ("Tipo de banda");
}

juce::Rectangle<float> ShapeSelector::buttonBounds (int index) const
{
    return { 2.0f + (float) index * (buttonSize + 2), 2.0f, (float) buttonSize, (float) buttonSize };
}

int ShapeSelector::buttonAt (juce::Point<float> position) const
{
    for (int i = 0; i < dsp::eq::numFilterTypes; ++i)
        if (buttonBounds (i).contains (position))
            return i;
    return -1;
}

void ShapeSelector::setSelected (int typeIndex)
{
    if (typeIndex != selected)
    {
        selected = typeIndex;
        repaint();
    }
}

void ShapeSelector::setAccentColour (juce::Colour colour)
{
    if (colour != accent)
    {
        accent = colour;
        repaint();
    }
}

void ShapeSelector::paint (juce::Graphics& g)
{
    const auto& theme = themeOf (*this);
    const auto& c = theme.colours;
    const auto bounds = getLocalBounds().toFloat().reduced (0.5f);
    g.setColour (c.background);
    g.fillRoundedRectangle (bounds, theme.metrics.radiusControl);
    g.setColour (c.border);
    g.drawRoundedRectangle (bounds, theme.metrics.radiusControl, 1.0f);

    for (int i = 0; i < dsp::eq::numFilterTypes; ++i)
    {
        const auto area = buttonBounds (i);
        if (i == selected || i == hovered)
        {
            g.setColour (i == selected ? c.border : c.elevated);
            g.fillRoundedRectangle (area, 5.0f);
        }
        const auto colour = i == selected ? accent : (i == hovered ? c.textSecondary : c.textMuted);
        icons::draw (g, icons::eqShape (i), area, 16.0f, colour, 1.5f);
    }
}

void ShapeSelector::mouseMove (const juce::MouseEvent& e)
{
    const auto index = buttonAt (e.position);
    if (index != hovered)
    {
        hovered = index;
        repaint();
    }
    if (index >= 0)
        setTooltip (param::eqTypeNames()[index]);
}

void ShapeSelector::mouseExit (const juce::MouseEvent&)
{
    hovered = -1;
    repaint();
}

void ShapeSelector::mouseDown (const juce::MouseEvent& e)
{
    const auto index = buttonAt (e.position);
    if (index < 0 || ! isEnabled())
        return;
    setSelected (index);
    if (onChange)
        onChange (index);
}

std::unique_ptr<juce::AccessibilityHandler> ShapeSelector::createAccessibilityHandler()
{
    return std::make_unique<juce::AccessibilityHandler> (*this, juce::AccessibilityRole::group);
}

//==============================================================================
CharacterButton::CharacterButton() : juce::Button (juce::String (juce::CharPointer_UTF8 ("Car\xc3\xa1" "cter")))
{
    setWantsKeyboardFocus (false); // the space bar must keep reaching FL Studio
    setMouseClickGrabsKeyboardFocus (false);
    setTooltip (pm::ui::text ("Car\xc3\xa1" "cter de la banda\nClic: Clean, Subtle, Warm. Subtle satura su zona con suavidad (tipo "
                      "transformador) y Warm, m\xc3\xa1s (tipo v\xc3\xa1lvula); m\xc3\xa1s cuanto m\xc3\xa1s realza. "
                      "Clean: transparente."));
    setCharacter (eq::Character::clean);
}

void CharacterButton::setCharacter (eq::Character newCharacter)
{
    if (newCharacter == character && getTitle().contains (param::eqCharacterNames()[(int) character]))
        return;
    character = newCharacter;
    setTitle (pm::ui::text ("Car\xc3\xa1" "cter: ") + param::eqCharacterNames()[(int) character]);
    repaint();
}

int CharacterButton::preferredWidth (const Theme& theme)
{
    auto widest = 0.0f;
    for (const auto& name : param::eqCharacterNames())
        widest = juce::jmax (widest, textWidth (theme.ui (11.5f, Weight::medium), name));
    return 8 + 8 + 5 + (int) std::ceil (widest) + 9;
}

void CharacterButton::clicked()
{
    const auto next = (eq::Character) (((int) character + 1) % eq::numCharacters);
    setCharacter (next);
    if (onChange)
        onChange (next);
}

void CharacterButton::paintButton (juce::Graphics& g, bool isMouseOver, bool)
{
    const auto& theme = themeOf (*this);
    const auto& c = theme.colours;
    const auto r = getLocalBounds().toFloat().reduced (0.5f);
    const auto strength = character == eq::Character::warm ? 1.0f : character == eq::Character::subtle ? 0.5f : 0.0f;
    const auto alpha = isEnabled() ? 1.0f : 0.45f;

    g.setColour ((strength > 0.0f ? c.heat.withAlpha (0.12f + 0.2f * strength) : (isMouseOver ? c.elevatedHigh : c.background))
                     .withMultipliedAlpha (alpha));
    g.fillRoundedRectangle (r, 6.0f);
    g.setColour ((strength > 0.0f ? c.heat.withAlpha (0.5f + 0.5f * strength) : (isMouseOver ? c.borderHover : c.border))
                     .withMultipliedAlpha (alpha));
    g.drawRoundedRectangle (r, 6.0f, 1.0f);

    // A dot (empty for Clean, half or full red), then the name.
    auto area = getLocalBounds().toFloat().withTrimmedLeft (8.0f);
    const auto dot = area.removeFromLeft (8.0f).withSizeKeepingCentre (8.0f, 8.0f);
    if (strength > 0.0f)
    {
        g.setColour (c.heat.withAlpha ((0.55f + 0.45f * strength) * alpha));
        g.fillEllipse (dot);
    }
    else
    {
        g.setColour (c.textMuted.withMultipliedAlpha (alpha));
        g.drawEllipse (dot.reduced (0.5f), 1.0f);
    }
    area.removeFromLeft (5.0f);
    g.setColour ((strength > 0.0f ? c.text : c.textSecondary).withMultipliedAlpha (alpha));
    g.setFont (theme.ui (11.5f, Weight::medium));
    g.drawText (param::eqCharacterNames()[(int) character], area, juce::Justification::centredLeft, false);
}

float characterTint (const eq::BandParameters& band) noexcept
{
    if (! band.active || band.bypassed || band.character == eq::Character::clean)
        return 0.0f;
    // The amount the engine uses (full at +6 dB), then a little more up to +18 dB, where the
    // zone has much more level and saturates much more.
    const auto amount = dsp::eq::characterAmount (band.settings);
    const auto extra = dsp::eq::usesGain (band.settings.type)
                           ? juce::jlimit (0.0, 1.0, (std::abs (band.settings.gainDb) - 6.0) / 12.0)
                           : 0.0;
    const auto mode = band.character == eq::Character::warm ? 1.0 : 0.5;
    return (float) (mode * amount * (1.0 + 0.5 * extra));
}

//==============================================================================
EqBandPanel::EqBandPanel (EqController& c)
    : controller (c), solo ("Solo"), bypass ("Bypass"), remove ("Eliminar banda", icons::Icon::trash, 16.0f)
{
    shapes.setTooltip (text ("Tipo de banda\nCampana, shelves, cortes, notch, pasa-banda o tilt."));
    shapes.onChange = [this] (int type)
    {
        if (band >= 0)
            controller.setType (band, (FilterType) type);
        updateEnablement();
        repaint();
    };

    solo.setClickingTogglesState (true);
    solo.setTooltip (text ("Solo\nEscucha solo la zona que toca esta banda (en los cortes, lo que quitan)."));
    solo.onClick = [this] { controller.setSoloBand (solo.getToggleState() ? band : -1); };

    character.onChange = [this] (eq::Character next)
    {
        if (band >= 0)
            controller.setCharacter (band, next);
        repaint (characterLabel);
    };

    bypass.setTooltip (text ("Bypass de la banda\nLa deja sin efecto sin borrarla (tambi\xc3\xa9n Alt+clic en su punto)."));
    remove.setTooltip (text ("Eliminar banda\nTambi\xc3\xa9n con la tecla Supr."));
    remove.onClick = [this]
    {
        if (band >= 0)
            controller.deleteBand (band);
        refresh();
    };

    for (auto* comp : std::initializer_list<juce::Component*> { &shapes, &character, &solo, &bypass, &remove })
        addChildComponent (comp);

    refresh();
}

Knob* EqBandPanel::getKnob (EqField field) const
{
    switch (field)
    {
        case EqField::frequency: return frequency.get();
        case EqField::gain:      return gain.get();
        case EqField::q:         return q.get();
        case EqField::slope:     return slope.get();
        case EqField::active:
        case EqField::type:
        case EqField::bypass:
        case EqField::character: break;
    }
    return nullptr;
}

void EqBandPanel::refresh()
{
    const auto selected = controller.getSelectedBand();
    if (selected != band)
    {
        band = selected;
        rebuild();
    }
    if (band < 0)
        return;

    const auto b = controller.getBand (band);
    if ((int) b.settings.type != shownType)
    {
        shownType = (int) b.settings.type;
        shapes.setSelected (shownType);
        repaint (titleArea);
    }
    updateEnablement();
    character.setCharacter (b.character);
    solo.setToggleState (controller.getSoloBand() == band, juce::dontSendNotification);
}

void EqBandPanel::rebuild()
{
    for (auto* knob : { frequency.get(), gain.get(), q.get(), slope.get() })
        if (knob != nullptr)
            removeChildComponent (knob);
    frequency.reset();
    gain.reset();
    q.reset();
    slope.reset();
    shownType = -1;

    const auto visible = band >= 0;
    for (auto* comp : std::initializer_list<juce::Component*> { &shapes, &character, &solo, &bypass, &remove })
        comp->setVisible (visible);

    if (visible)
    {
        const auto accent = themeOf (*this).eqBandColour (band);
        shapes.setAccentColour (accent);
        frequency = std::make_unique<Knob> (controller.parameter (band, EqField::frequency), "Frecuencia");
        gain = std::make_unique<Knob> (controller.parameter (band, EqField::gain), "Ganancia");
        q = std::make_unique<Knob> (controller.parameter (band, EqField::q), "Q");
        slope = std::make_unique<Knob> (controller.parameter (band, EqField::slope), "Pendiente");

        frequency->setFormatter ([] (float v) { return format::frequency (v); });
        gain->setFormatter ([] (float v) { return format::decibels (v, 1, true); });
        q->setFormatter ([] (float v) { return format::number (v, 2); });
        slope->setFormatter ([] (float v)
                             {
                                 const auto index = juce::jlimit (0, (int) dsp::eq::slopesDbPerOctave.size() - 1, juce::roundToInt (v));
                                 return juce::String (dsp::eq::slopesDbPerOctave[(size_t) index]) + " dB/oct";
                             });

        frequency->setTooltip (text ("Frecuencia\nDe 10 Hz a 30 kHz. Doble clic: valor por defecto; Alt+clic: escribirla."));
        gain->setTooltip (text ("Ganancia\n\xc2\xb1" "30 dB. Solo en campana, shelves y tilt."));
        q->setTooltip (text ("Q\nAnchura de la banda: m\xc3\xa1s Q, m\xc3\xa1s estrecha. En los cortes, la resonancia."));
        slope->setTooltip (text ("Pendiente\nDe 6 a 96 dB/oct. Solo en los cortes de graves y agudos."));

        for (auto* knob : { frequency.get(), gain.get(), q.get(), slope.get() })
        {
            knob->setAccentColour (accent);
            addAndMakeVisible (*knob);
        }
        bypass.attachTo (controller.parameter (band, EqField::bypass));
    }

    refresh();
    resized();
    repaint();
}

void EqBandPanel::updateEnablement()
{
    if (band < 0 || gain == nullptr)
        return;
    const auto b = controller.getBand (band);
    gain->setEnabled (dsp::eq::usesGain (b.settings.type));
    q->setEnabled (dsp::eq::usesQ (b.settings.type, b.settings.slopeIndex));
    slope->setEnabled (dsp::eq::usesSlope (b.settings.type));
}

void EqBandPanel::lookAndFeelChanged()
{
    if (band < 0)
        return;
    const auto accent = themeOf (*this).eqBandColour (band);
    shapes.setAccentColour (accent);
    for (auto* knob : { frequency.get(), gain.get(), q.get(), slope.get() })
        if (knob != nullptr)
            knob->setAccentColour (accent);
}

void EqBandPanel::paint (juce::Graphics& g)
{
    const auto& theme = themeOf (*this);
    const auto& c = theme.colours;
    const auto bounds = getLocalBounds().toFloat().reduced (0.5f);
    g.setColour (c.panelRaised);
    g.fillRoundedRectangle (bounds, theme.metrics.radiusCard);
    g.setColour (c.border);
    g.drawRoundedRectangle (bounds, theme.metrics.radiusCard, 1.0f);

    if (band < 0)
    {
        g.setColour (c.textMuted);
        g.setFont (theme.ui (12.0f));
        g.drawText (text ("Selecciona una banda en la gr\xc3\xa1" "fica, o haz doble clic en ella para crear una."), getLocalBounds(),
                    juce::Justification::centred, true);
        return;
    }

    // Badge with the band number, then "Banda 3 · Campana".
    const auto accent = theme.eqBandColour (band);
    auto title = titleArea;
    const auto badge = title.removeFromLeft (20).withSizeKeepingCentre (20, 20).toFloat();
    g.setColour (controller.getBand (band).bypassed ? c.textDim : accent);
    g.fillEllipse (badge);
    g.setColour (c.onAccent);
    g.setFont (theme.ui (11.0f, Weight::semiBold));
    g.drawText (juce::String (band + 1), badge, juce::Justification::centred, false);
    title.removeFromLeft (8);
    g.setColour (c.text);
    g.setFont (theme.ui (13.0f, Weight::medium));
    const auto typeName = param::eqTypeNames()[juce::jmax (0, shownType)];
    g.drawText ("Banda " + juce::String (band + 1) + text (" \xc2\xb7 ") + typeName, title, juce::Justification::centredLeft, true);

    g.setColour (c.border);
    g.fillRect (separator);

    // "CARÁCTER" under its button, like the knobs' names.
    g.setColour (c.textMuted);
    g.setFont (theme.label());
    g.drawText (text ("CAR\xc3\x81" "CTER"), characterLabel, juce::Justification::centredTop, false);
}

void EqBandPanel::resized()
{
    auto area = getLocalBounds().reduced (14, 10);

    // Left column: title over the shape selector.
    const auto shapeSize = shapes.getPreferredBounds();
    auto left = area.removeFromLeft (shapeSize.getWidth());
    const auto columnHeight = 20 + 8 + shapeSize.getHeight();
    left = left.withSizeKeepingCentre (left.getWidth(), columnHeight);
    titleArea = left.removeFromTop (20);
    left.removeFromTop (8);
    shapes.setBounds (left.removeFromTop (shapeSize.getHeight()));

    area.removeFromLeft (10);
    separator = area.removeFromLeft (1);
    area.removeFromLeft (10);

    // Right: delete, then Solo over Bypass.
    remove.setBounds (area.removeFromRight (28).withSizeKeepingCentre (28, 28));
    area.removeFromRight (10);
    auto buttons = area.removeFromRight (64).withSizeKeepingCentre (64, 2 * 28 + 6);
    solo.setBounds (buttons.removeFromTop (28));
    buttons.removeFromTop (6);
    bypass.setBounds (buttons.removeFromTop (28));

    // Knobs, left to right, then the character: its button level with the knobs, its name
    // level with theirs.
    if (frequency != nullptr)
    {
        const auto knobSize = frequency->getPreferredBounds();
        const auto buttonWidth = CharacterButton::preferredWidth (themeOf (*this));
        const auto columnWidth = juce::jmax (buttonWidth, 64);
        const auto knobWidth = juce::jlimit (60, juce::jmax (knobSize.getWidth(), 76), (area.getWidth() - columnWidth - 4 * 4) / 4);
        auto x = area.getX();
        juce::Rectangle<int> knobBounds;
        for (auto* knob : { frequency.get(), gain.get(), q.get(), slope.get() })
        {
            knobBounds = juce::Rectangle<int> (x, area.getY(), knobWidth, area.getHeight()).withSizeKeepingCentre (knobWidth, knobSize.getHeight());
            knob->setBounds (knobBounds);
            x += knobWidth + 4;
        }
        const auto width = buttonWidth;
        auto column = juce::Rectangle<int> (x, knobBounds.getY(), columnWidth, knobBounds.getHeight());
        characterLabel = column.removeFromBottom (14);
        character.setBounds (column.withSizeKeepingCentre (width, 26).translated (0, -6));
    }
}

} // namespace pm::ui
