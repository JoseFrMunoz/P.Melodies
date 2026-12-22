// SPDX-License-Identifier: AGPL-3.0-or-later
// Copyright (C) 2026 JoseFrMunoz
// This file is part of P.Melodies. See LICENSE for the full license text.

#include "ui/layout/SettingsPanel.h"

#include "PluginProcessor.h"
#include "Version.h"
#include "core/ValueFormat.h"
#include "ui/theme/LookAndFeel.h"

namespace pm::ui
{

namespace
{
juce::String text (const char* utf8) { return juce::String (juce::CharPointer_UTF8 (utf8)); }

juce::RangedAudioParameter& parameter (PMelodiesProcessor& p, const char* id)
{
    auto* result = p.getState().getParameter (id);
    jassert (result != nullptr);
    return *result;
}

constexpr int padding = 14;
constexpr int rowLabelWidth = 110;
constexpr int sizeTop = 50;     // section tops, from the panel's top edge
constexpr int themeTop = 112;
constexpr int qualityTop = 200;
constexpr int safetyTop = 294;
constexpr int labelGap = 20;    // from a section label to its controls

juce::StringArray windowSizeOptions()
{
    juce::StringArray options;
    for (const auto percent : Preferences::windowScales)
        options.add (juce::String (percent) + " %");
    return options;
}

int indexOfScale (int percent)
{
    int index = 0;
    for (const auto scale : Preferences::windowScales)
    {
        if (scale == percent)
            return index;
        ++index;
    }
    return 1;
}
} // namespace

//==============================================================================
ThemeCard::ThemeCard (ThemeId themeId) : juce::Button (Theme::get (themeId).name), id (themeId)
{
    setTooltip (Theme::get (id).name + "\n" + Theme::get (id).description);
}

void ThemeCard::paintButton (juce::Graphics& g, bool isMouseOver, bool)
{
    const auto& current = themeOf (*this);
    const auto& c = current.colours;
    const auto& shown = Theme::get (id);
    const auto selected = current.id == id;
    const auto bounds = getLocalBounds().toFloat().reduced (0.5f);

    g.setColour (selected ? c.elevated : c.panel);
    g.fillRoundedRectangle (bounds, current.metrics.radiusCard);
    g.setColour (selected ? c.accent : isMouseOver ? c.borderHover : c.border);
    g.drawRoundedRectangle (bounds, current.metrics.radiusCard, selected ? 1.5f : 1.0f);

    // Three swatches: background, panel, accent of the look it stands for.
    constexpr float swatch = 12.0f, gap = 2.0f;
    auto x = bounds.getCentreX() - (3.0f * swatch + 2.0f * gap) * 0.5f;
    for (const auto colour : { shown.colours.background, shown.colours.text, shown.colours.accent })
    {
        const juce::Rectangle<float> r (x, bounds.getY() + 9.0f, swatch, swatch);
        g.setColour (colour);
        g.fillRoundedRectangle (r, 2.5f);
        g.setColour (c.borderHover);
        g.drawRoundedRectangle (r.reduced (0.5f), 2.5f, 1.0f);
        x += swatch + gap;
    }

    g.setColour (selected ? c.text : c.textSecondary);
    g.setFont (current.ui (11.0f, Weight::medium));
    g.drawText (shown.name, bounds.withTrimmedTop (24.0f).withTrimmedBottom (4.0f), juce::Justification::centred, false);
}

//==============================================================================

SettingsOverlay::SettingsOverlay (PMelodiesProcessor& p)
    : windowSize (windowSizeOptions()),
      realtimeQuality (param::realtimeQualityChoices()),
      offlineQuality (param::offlineQualityChoices()),
      clipperSwitch (text ("Clipper de seguridad")),
      ceiling (parameter (p, param::id::clipperCeiling), "Techo", Knob::Style::valueOnly),
      tooltipsSwitch (text ("Tooltips de ayuda")),
      repositoryLink ("Ver en GitHub", juce::URL (info::repositoryUrl))
{
    setTitle ("Ajustes");
    setWantsKeyboardFocus (true);

    auto& preferences = Preferences::get();
    windowSize.setTooltip (text ("Tama\xc3\xb1o de ventana\nPara todas las instancias de P.Melodies."));
    windowSize.onChange = [] (int index) { Preferences::get().setWindowScalePercent (Preferences::windowScales[index]); };

    for (int i = 0; i < numThemes; ++i)
    {
        auto& card = themeCards[(size_t) i];
        card = std::make_unique<ThemeCard> ((ThemeId) i);
        card->onClick = [id = card->id] { Preferences::get().setThemeKey (Theme::get (id).key); };
        addAndMakeVisible (*card);
    }

    tooltipsSwitch.setTooltip (text ("Tooltips de ayuda\nLas explicaciones que aparecen al dejar el rat\xc3\xb3n sobre un control."));
    tooltipsSwitch.onClick = [this] { Preferences::get().setTooltipsEnabled (tooltipsSwitch.getToggleState()); };

    preferencesChanged();
    preferences.addListener (this);

    realtimeQuality.attachTo (parameter (p, param::id::qualityRealtime));
    realtimeQuality.setTooltip (text ("Al reproducir\nOversampling m\xc3\xadnimo de los m\xc3\xb3" "dulos mientras suena el proyecto."));
    offlineQuality.attachTo (parameter (p, param::id::qualityOffline));
    offlineQuality.setTooltip (text ("Al exportar\nOversampling m\xc3\xadnimo al renderizar. M\xc3\xa1s calidad, m\xc3\xa1s CPU."));

    clipperSwitch.attachTo (parameter (p, param::id::clipperEnabled));
    clipperSwitch.setTooltip (text ("Clipper de seguridad\nRecorte suave al final de la cadena: la salida nunca supera el techo."));

    ceiling.setFormatter ([] (float v) { return "techo " + format::decibels (v, 1, true); });
    ceiling.setTooltip (text ("Techo del clipper\nDe \xe2\x88\x92" "6 a 0 dBFS. Arrastra, Alt+clic para escribirlo, doble clic: \xe2\x88\x92" "0,3 dB."));

    closeButton.setTooltip ("Cerrar");
    closeButton.onClick = [this] { close(); };

    repositoryLink.setFont (themeOf (*this).ui (11.0f), false, juce::Justification::centredLeft);

    for (auto* c : std::initializer_list<juce::Component*> { &closeButton, &windowSize, &realtimeQuality, &offlineQuality,
                                                              &clipperSwitch, &ceiling, &tooltipsSwitch, &repositoryLink })
        addAndMakeVisible (c);
}

SettingsOverlay::~SettingsOverlay() { Preferences::get().removeListener (this); }

void SettingsOverlay::preferencesChanged()
{
    const auto& preferences = Preferences::get();
    windowSize.setSelectedIndex (indexOfScale (preferences.getWindowScalePercent()), juce::dontSendNotification);
    tooltipsSwitch.setToggleState (preferences.areTooltipsEnabled(), juce::dontSendNotification);
    for (auto& card : themeCards)
        card->repaint();
}

juce::Rectangle<int> SettingsOverlay::getPanelBounds() const
{
    const auto& m = themeOf (*this).metrics;
    return getLocalBounds().reduced (padding).removeFromRight (m.settingsPanelWidth);
}

void SettingsOverlay::close()
{
    if (onClose)
        onClose();
}

void SettingsOverlay::paint (juce::Graphics& g)
{
    const auto& theme = themeOf (*this);
    const auto& c = theme.colours;

    g.fillAll (c.backdrop);

    const auto bounds = panel.toFloat();
    juce::DropShadow (c.shadow, 24, { 0, 8 }).drawForRectangle (g, panel);
    g.setColour (c.panelRaised);
    g.fillRoundedRectangle (bounds, theme.metrics.radiusPanel);
    g.setColour (c.border);
    g.drawRoundedRectangle (bounds.reduced (0.5f), theme.metrics.radiusPanel, 1.0f);

    auto inner = panel.reduced (padding);

    g.setColour (c.text);
    g.setFont (theme.display (15.0f));
    g.drawText ("Ajustes", inner.removeFromTop (28), juce::Justification::centredLeft, false);

    const auto sectionLabel = [&] (const char* utf8, int y)
    {
        g.setColour (c.textMuted);
        g.setFont (theme.label());
        g.drawText (text (utf8), juce::Rectangle<int> (inner.getX(), panel.getY() + y, inner.getWidth(), 14),
                    juce::Justification::centredLeft, false);
    };

    sectionLabel ("TAMA\xc3\x91O DE VENTANA", sizeTop);
    sectionLabel ("TEMA", themeTop);
    sectionLabel ("CALIDAD (OVERSAMPLING GLOBAL)", qualityTop);
    sectionLabel ("SEGURIDAD Y AYUDA", safetyTop);

    g.setColour (c.textSecondary);
    g.setFont (theme.ui (12.0f));
    g.drawText ("Al reproducir", realtimeQuality.getBounds().withX (inner.getX()).withWidth (rowLabelWidth),
                juce::Justification::centredLeft, false);
    g.drawText ("Al exportar", offlineQuality.getBounds().withX (inner.getX()).withWidth (rowLabelWidth),
                juce::Justification::centredLeft, false);

    // Footer: version and licence above a separator; the repository link sits underneath.
    auto footer = inner.removeFromBottom (50);
    g.setColour (c.border);
    g.fillRect (footer.removeFromTop (1));
    footer.removeFromTop (9);
    g.setColour (c.textMuted);
    g.setFont (theme.ui (11.0f));
    const auto about = juce::String (info::productName) + " v" + info::versionString + text (" \xc2\xb7 c\xc3\xb3" "digo abierto (AGPLv3)");
    g.drawText (about, footer.removeFromTop (16), juce::Justification::centredLeft, false);
}

void SettingsOverlay::resized()
{
    panel = getPanelBounds();
    const auto inner = panel.reduced (padding);

    closeButton.setBounds (juce::Rectangle<int> (28, 28).withPosition (inner.getRight() - 28, inner.getY()));

    const auto selectorRow = [&] (SegmentedSelector& selector, int y)
    {
        const auto size = selector.getPreferredBounds();
        selector.setBounds (inner.getX() + rowLabelWidth + 8, panel.getY() + y, size.getWidth(), size.getHeight());
    };
    const auto sizeBounds = windowSize.getPreferredBounds();
    windowSize.setBounds (inner.getX(), panel.getY() + sizeTop + labelGap, sizeBounds.getWidth(), sizeBounds.getHeight());

    constexpr int cardGap = 6, cardHeight = 46;
    const auto cardWidth = (inner.getWidth() - cardGap * (numThemes - 1)) / numThemes;
    for (int i = 0; i < numThemes; ++i)
        themeCards[(size_t) i]->setBounds (inner.getX() + i * (cardWidth + cardGap), panel.getY() + themeTop + labelGap, cardWidth, cardHeight);

    selectorRow (realtimeQuality, qualityTop + labelGap);
    selectorRow (offlineQuality, qualityTop + labelGap + 34);

    const auto switchSize = clipperSwitch.getPreferredBounds();
    clipperSwitch.setBounds (inner.getX(), panel.getY() + safetyTop + labelGap, switchSize.getWidth(), 20);
    const auto ceilingSize = ceiling.getPreferredBounds();
    ceiling.setBounds (inner.getRight() - ceilingSize.getWidth() - 10, panel.getY() + safetyTop + labelGap + 1, ceilingSize.getWidth() + 10, 18);
    const auto tooltipsSize = tooltipsSwitch.getPreferredBounds();
    tooltipsSwitch.setBounds (inner.getX(), panel.getY() + safetyTop + labelGap + 28, tooltipsSize.getWidth(), 20);

    repositoryLink.setBounds (inner.getX() - 2, inner.getBottom() - 22, 90, 20);
}

void SettingsOverlay::mouseDown (const juce::MouseEvent& e)
{
    if (! panel.contains (e.getPosition()))
        close();
}

bool SettingsOverlay::keyPressed (const juce::KeyPress& key)
{
    if (key == juce::KeyPress::escapeKey)
    {
        close();
        return true;
    }
    return false;
}

} // namespace pm::ui
