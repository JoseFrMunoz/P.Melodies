// SPDX-License-Identifier: AGPL-3.0-or-later
// Copyright (C) 2026 JoseFrMunoz
// This file is part of P.Melodies. See LICENSE for the full license text.

#include "ui/layout/ModulePanel.h"

#include "ui/ModuleInfo.h"
#include "ui/theme/LookAndFeel.h"

namespace pm::ui
{

ModulePanel::ModulePanel (PMelodiesProcessor& processor) : eqPanel (processor), compPanel (processor), satPanel (processor), distPanel (processor)
{
    addChildComponent (eqPanel);
    addChildComponent (compPanel);
    addChildComponent (satPanel);
    addChildComponent (distPanel);

    infoButton.setTooltip (juce::String (juce::CharPointer_UTF8 ("Informaci\xc3\xb3n\nQu\xc3\xa9 hace este m\xc3\xb3" "dulo y cada uno de sus controles.")));
    infoButton.onClick = [this]
    {
        if (onInfoClicked)
            onInfoClicked (module);
    };
    addAndMakeVisible (infoButton); // above the pages
    setModule (ModuleId::eq);
}

void ModulePanel::setModule (ModuleId id)
{
    module = id;
    setTitle (moduleInfo (id).title);
    eqPanel.setVisible (id == ModuleId::eq);
    compPanel.setVisible (id == ModuleId::compressor);
    satPanel.setVisible (id == ModuleId::saturation);
    distPanel.setVisible (id == ModuleId::distortion);
    infoButton.toFront (false);
    placeInfoButton();
    repaint();
}

void ModulePanel::refresh()
{
    if (eqPanel.isVisible())
        eqPanel.refresh();

    // The compressor's meter is read even while its page is hidden: the chain row shows it.
    compPanel.updateMeter();
    if (compPanel.isVisible())
        compPanel.refresh();

    if (satPanel.isVisible())
        satPanel.refresh();

    // The waveform frames are taken (or thrown away while hidden) always, so none go stale.
    distPanel.updateScope();
    if (distPanel.isVisible())
        distPanel.refresh();
}

void ModulePanel::resized()
{
    eqPanel.setBounds (getLocalBounds());
    compPanel.setBounds (getLocalBounds());
    satPanel.setBounds (getLocalBounds());
    distPanel.setBounds (getLocalBounds());
    placeInfoButton();
}

void ModulePanel::placeInfoButton()
{
    // Every page lays its header out the same way: 16 px margin, the colour square, the title.
    const auto titleWidth = (int) std::ceil (textWidth (themeOf (*this).display (16.0f), moduleInfo (module).title));
    infoButton.setBounds (16 + 20 + titleWidth + 4, 12 + 14 - 11, 22, 22);
}

void ModulePanel::lookAndFeelChanged() { placeInfoButton(); }

void ModulePanel::paint (juce::Graphics& g)
{
    // Every module page draws itself; this only shows while none is laid out yet.
    g.fillAll (themeOf (*this).colours.background);
}

} // namespace pm::ui
