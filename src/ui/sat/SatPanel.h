// SPDX-License-Identifier: AGPL-3.0-or-later
// Copyright (C) 2026 JoseFrMunoz
// This file is part of P.Melodies. See LICENSE for the full license text.

#pragma once

#include "ui/components/Buttons.h"
#include "ui/components/HoldToggleButton.h"
#include "ui/components/Knob.h"
#include "ui/components/SegmentedSelector.h"
#include "ui/sat/SatController.h"
#include "ui/sat/ModulationRow.h"
#include "ui/sat/SatDisplay.h"
#include "ui/sat/SourceEditor.h"
#include "ui/sat/StyleMenu.h"

#include <array>
#include <memory>
#include <optional>

namespace pm
{
class PMelodiesProcessor;
}

namespace pm::ui
{

/**
    The multiband saturation's page (designs 03 and 03b):

        Saturación multibanda  3 de 6 bandas                   OVERSAMPLING [Off 2x 4x 8x]  [+ Banda]
        ┌ band display ─────────────────────────────────────────────────────────────────────────┐
        ┌ BANDA 2 · ESTILO [Válvula cálida ^]  Drive Mix Feedback Frec.FB Dynamics Nivel  [Solo] ┐
        │ TONO DE LA BANDA   Graves  Medios  Agudos  Presencia                            [Bypass]│
        MODULACIÓN  (● Seguidor 1) (● Generador 1)  [+ Modulación]  hint

    The modulation (designs 08): a source's chip opens its editor over the display; "+ Modulación"
    opens the menu of kinds above the button.
*/
class SatPanel final : public juce::Component
{
public:
    explicit SatPanel (PMelodiesProcessor& processor);
    ~SatPanel() override;

    /** 30 times a second while visible: values changed elsewhere, selection, display. */
    void refresh();

    /** "3 de 6 bandas". */
    juce::String subtitle() const;

    /** "3 bandas", for the chain panel. */
    juce::String chainStatus() const;

    /** Opens the grid of styles of the selected band: over the card's style button, or under `anchor` (the mini panel's). */
    void openStyleMenu (std::optional<juce::Rectangle<int>> anchor = std::nullopt);
    void closeStyleMenu();
    bool isStyleMenuOpen() const noexcept { return menuLayer != nullptr; }

    // For tests and screenshots.
    SatController& getController() noexcept { return controller; }
    SatDisplay& getDisplay() noexcept { return display; }
    SegmentedSelector& getOversamplingSelector() noexcept { return oversampling; }
    PillButton& getAddButton() noexcept { return addBand; }
    HoldToggleButton& getSoloButton() noexcept { return solo; }
    PillButton* getBypassButton() noexcept { return bypass.get(); }
    juce::Button& getStyleButton() noexcept;
    StyleMenu* getStyleMenu() noexcept;
    Knob* getKnob (param::SatField field) const;
    int getShownBand() const noexcept { return shownBand; }

    // Modulation.
    ModulationRow& getModulationRow() noexcept { return modulationRow; }
    void openAddSourceMenu();
    void closeAddSourceMenu();
    AddSourceMenu* getAddSourceMenu() noexcept;
    /** Adds a source of that kind (as the menu does) and opens its editor. Returns it, or −1 when full. */
    int addSource (bool generator);
    void openSourceEditor (int source);
    void closeSourceEditor();
    SourceEditor* getSourceEditor() noexcept { return sourceEditor.get(); }

    void paint (juce::Graphics&) override;
    void resized() override;

    static constexpr int displayHeight = 162;
    static constexpr int modulationRowHeight = 40;

private:
    class StyleButton;
    class MenuLayer;
    class AddMenuLayer;

    void rebuildBandControls();
    float read (const char* parameterId) const;

    PMelodiesProcessor& processor;
    SatController controller;
    SegmentedSelector oversampling;
    PillButton addBand;
    SatDisplay display;
    std::unique_ptr<StyleButton> styleButton;
    std::array<std::unique_ptr<Knob>, param::numSatFields> knobs; // indexed by SatField (style and bypass unused)
    HoldToggleButton solo;
    std::unique_ptr<PillButton> bypass;
    std::unique_ptr<MenuLayer> menuLayer;
    std::optional<juce::Rectangle<int>> menuAnchor;
    ModulationRow modulationRow;
    std::unique_ptr<AddMenuLayer> addMenuLayer;
    std::unique_ptr<SourceEditor> sourceEditor;

    int shownBand = -1;
    juce::String shownSubtitle;
    juce::Rectangle<int> headerArea, oversamplingLabel, card, styleLabel, toneSeparator, toneLabel;
};

} // namespace pm::ui
