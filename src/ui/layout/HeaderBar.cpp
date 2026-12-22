// SPDX-License-Identifier: AGPL-3.0-or-later
// Copyright (C) 2026 JoseFrMunoz
// This file is part of P.Melodies. See LICENSE for the full license text.

#include "ui/layout/HeaderBar.h"

#include "Version.h"
#include "ui/ModuleInfo.h"
#include "ui/theme/LookAndFeel.h"

namespace pm::ui
{

HeaderBar::HeaderBar()
{
    presetMenu.setShowsChevron (true);
    presetMenu.setTitle ("Presets");
    setPreset ("Init", "Por defecto", false);
    presetMenu.setTooltip (juce::String (juce::CharPointer_UTF8 ("Presets\nAbre el navegador: busca, filtra por categor\xc3\xad" "a y carga "
                                                                 "con doble clic. Un asterisco indica cambios sin guardar.")));
    previousPreset.setTooltip (juce::String (juce::CharPointer_UTF8 ("Preset anterior\nEl anterior de la lista del navegador, con su filtro y su b\xc3\xbasqueda.")));
    nextPreset.setTooltip (juce::String (juce::CharPointer_UTF8 ("Preset siguiente\nEl siguiente de la lista del navegador, con su filtro y su b\xc3\xbasqueda.")));
    savePreset.setTooltip (juce::String (juce::CharPointer_UTF8 ("Guardar preset\nGuarda el sonido actual con un nombre y una categor\xc3\xad" "a. "
                                                                 "No tiene atajo de teclado.")));
    presetMenu.onClick = [this] { if (onPresetMenu) onPresetMenu(); };
    previousPreset.onClick = [this] { if (onPresetStep) onPresetStep (-1); };
    nextPreset.onClick = [this] { if (onPresetStep) onPresetStep (1); };
    savePreset.onClick = [this] { if (onSavePreset) onSavePreset(); };
    for (auto* c : std::initializer_list<juce::Component*> { &previousPreset, &presetMenu, &nextPreset, &savePreset })
        addAndMakeVisible (c);

    settings.setTooltip (juce::String (juce::CharPointer_UTF8 ("Ajustes\nTama\xc3\xb1o de ventana, tema, calidad, clipper y tooltips.")));
    settings.onClick = [this]
    {
        if (onSettingsClicked)
            onSettingsClicked();
    };
    addAndMakeVisible (settings);

    themeButton.setTooltip (juce::String (juce::CharPointer_UTF8 ("Tema de aspecto\nOscuro, Claro, Ne\xc3\xb3n o Vintage. Se guarda para todas las instancias.")));
    themeButton.onClick = [this]
    {
        if (onThemeClicked)
            onThemeClicked (themeButton);
    };
    addAndMakeVisible (themeButton);

    undo.setTooltip ("Deshacer\nCtrl+Z. Hasta 100 pasos; cada gesto es un paso.");
    redo.setTooltip (juce::String (juce::CharPointer_UTF8 ("Rehacer\nCtrl+Y o Ctrl+May\xc3\xbas+Z.")));
    undo.onClick = [this] { if (onUndo) onUndo(); };
    redo.onClick = [this] { if (onRedo) onRedo(); };
    addAndMakeVisible (undo);
    addAndMakeVisible (redo);
    setUndoState (false, false);

    abSelector.setTooltip (juce::String (juce::CharPointer_UTF8 ("Comparaci\xc3\xb3n A/B\nDos versiones completas del sonido para "
                                                                 "compararlas. Teclas A y B. Las dos se guardan con el proyecto.")));
    abSelector.onChange = [this] (int slot)
    {
        if (onSlotChosen)
            onSlotChosen (slot);
    };
    copyAToB.onClick = [this]
    {
        if (onCopySlot)
            onCopySlot();
    };
    addAndMakeVisible (abSelector);
    addAndMakeVisible (copyAToB);
    setActiveSlot (0);
}

void HeaderBar::setPreset (const juce::String& category, const juce::String& name, bool modified)
{
    const auto text = modified ? name + " *" : name;
    if (presetMenu.getButtonText() == text && presetMenu.getPrefixText() == category + " / ")
        return;
    presetMenu.setPrefix (category + " / ");
    presetMenu.setButtonText (text);
}

void HeaderBar::setActiveSlot (int slot)
{
    abSelector.setSelectedIndex (slot, juce::dontSendNotification);
    const auto from = slot == 0 ? "A" : "B", to = slot == 0 ? "B" : "A";
    copyAToB.setTitle (juce::String ("Copiar ") + from + " en " + to);
    copyAToB.setTooltip (copyAToB.getTitle() + "\nPasa el sonido de " + from + " a " + to + ". Se puede deshacer.");
}

void HeaderBar::setUndoState (bool canUndo, bool canRedo)
{
    undo.setEnabled (canUndo);
    redo.setEnabled (canRedo);
}

juce::PopupMenu HeaderBar::makeThemeMenu (ThemeId current, std::function<void (ThemeId)> onChosen)
{
    juce::PopupMenu menu;
    for (int i = 0; i < numThemes; ++i)
    {
        const auto id = (ThemeId) i;
        menu.addItem (juce::PopupMenu::Item (Theme::get (id).name)
                          .setTicked (id == current)
                          .setAction ([onChosen, id] { onChosen (id); }));
    }
    return menu;
}

void HeaderBar::paint (juce::Graphics& g)
{
    const auto& theme = themeOf (*this);
    const auto& c = theme.colours;

    g.fillAll (c.panel);
    g.setColour (c.borderSubtle);
    g.fillRect (getLocalBounds().removeFromBottom (1));

    const auto logo = juce::Rectangle<float> (14.0f, 0.0f, 22.0f, (float) getHeight());
    icons::drawLogo (g, logo, c.accent, c.text, theme.display (11.0f));

    g.setColour (c.text);
    g.setFont (theme.display (15.0f));
    g.drawText (info::productName, juce::Rectangle<int> (44, 0, 130, getHeight()), juce::Justification::centredLeft, false);

    g.setColour (c.border);
    g.fillRect (separatorA);
    g.fillRect (separatorB);
}

void HeaderBar::resized()
{
    const auto& theme = themeOf (*this);
    const auto size = theme.metrics.iconButtonSize;
    auto row = getLocalBounds().reduced (14, 0).withTrimmedBottom (1);
    const auto centred = [&row] (int width, int height) { return juce::Rectangle<int> (width, height).withCentre ({ 0, row.getCentreY() }); };

    row.removeFromLeft (166 + 10); // logo and name

    const auto place = [&] (juce::Component& c, int width, int height, int gapAfter, bool fromRight)
    {
        auto area = fromRight ? row.removeFromRight (width) : row.removeFromLeft (width);
        c.setBounds (centred (width, height).withX (area.getX()));
        if (fromRight)
            row.removeFromRight (gapAfter);
        else
            row.removeFromLeft (gapAfter);
    };

    place (previousPreset, size, size, 4, false);
    place (presetMenu, 230, theme.metrics.controlHeight, 4, false);
    place (nextPreset, size, size, 4, false);
    place (savePreset, size, size, 0, false);

    place (settings, size, size, 10, true);
    place (themeButton, size, size, 10, true);
    separatorB = centred (1, 20).withX (row.removeFromRight (1).getX());
    row.removeFromRight (10);
    place (redo, size, size, 10, true);
    place (undo, size, size, 10, true);
    separatorA = centred (1, 20).withX (row.removeFromRight (1).getX());
    row.removeFromRight (10);
    place (copyAToB, size, size, 10, true);
    const auto ab = abSelector.getPreferredBounds();
    place (abSelector, ab.getWidth() + 14, 28, 0, true);
}

} // namespace pm::ui
