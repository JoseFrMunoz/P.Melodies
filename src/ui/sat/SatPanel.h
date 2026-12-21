// SPDX-License-Identifier: AGPL-3.0-or-later
// Copyright (C) 2026 JoseFrMunoz
// This file is part of P.Melodies. See LICENSE for the full license text.

#pragma once

#include "ui/components/Buttons.h"
#include "ui/components/HoldToggleButton.h"
#include "ui/components/Knob.h"
#include "ui/components/SegmentedSelector.h"
#include "ui/sat/SatController.h"
#include "ui/sat/SatDisplay.h"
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
        Arrastra los crossovers para mover los cortes · …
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

    void paint (juce::Graphics&) override;
    void resized() override;

    static constexpr int displayHeight = 186;

private:
    class StyleButton;
    class MenuLayer;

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

    int shownBand = -1;
    juce::String shownSubtitle;
    juce::Rectangle<int> headerArea, oversamplingLabel, card, styleLabel, toneSeparator, toneLabel, hint;
};

} // namespace pm::ui
