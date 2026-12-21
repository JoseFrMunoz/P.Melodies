// SPDX-License-Identifier: AGPL-3.0-or-later
// Copyright (C) 2026 JoseFrMunoz
// This file is part of P.Melodies. See LICENSE for the full license text.

#pragma once

#include "modules/sat/SatModulation.h"
#include "modules/sat/SatModulationMonitor.h"
#include "ui/components/Buttons.h"

#include <functional>
#include <memory>
#include <vector>

namespace pm
{
class PMelodiesProcessor;
class SatModulationStore;
} // namespace pm

namespace pm::ui
{

/** Texts and small drawings of the saturation's modulation, shared by the row and the editors. */
namespace modview
{
/** "Seguidor 1" … "Generador 4". */
juce::String sourceName (int source);

/** "Entrada", "Sidechain", "Banda 2". */
juce::String inputName (int input);

/** What a source hears, as the dropdown lists it: Entrada, Sidechain, Banda 1 … Banda n. */
juce::StringArray inputChoices (int numBands);

/** Second line of a source's chip: "Banda 1 · envolvente", "Entrada · −24 dB". */
juce::String summary (const sat::mod::Settings& settings, int source);

/** The generator's shape (fixed proportions; its sustain and slopes), as on its chip. */
juce::Path generatorShape (juce::Rectangle<float> area, float sustain, float attackSlope, float decaySlope, float releaseSlope);

/** A follower's last outputs, newest on the right (flat when it does not run). */
juce::Path followerTrace (juce::Rectangle<float> area, const sat::mod::Monitor& monitor, int source, int points);

/** The dot of a source (the handle to connect it): a filled dot inside a faint ring. */
void drawSourceDot (juce::Graphics& g, juce::Point<float> centre, juce::Colour colour);
} // namespace modview

/**
    The MODULACIÓN row under the band editor (designs 08): one chip per source (its dot, a live
    thumbnail, its name and what it hears), "+ Modulación" and a hint.

    - By default there is no source (design 08-01).
    - A click on a chip opens its editor (or closes it); a right click offers to remove it.
    - Chips share the width: with many sources they drop the thumbnail, then the second line.
*/
class ModulationRow final : public juce::Component
{
public:
    explicit ModulationRow (PMelodiesProcessor& processor);
    ~ModulationRow() override;

    /** 30 times a second: sources added or removed elsewhere, live thumbnails. */
    void refresh();

    /** The source whose editor is open (its chip is outlined), or −1. */
    void setSelectedSource (int source);
    int getSelectedSource() const noexcept { return selected; }

    std::function<void (int source)> onSourceClicked;
    std::function<void()> onAddClicked;

    /** Dragging a chip (from its dot or anywhere on it) to a knob to connect it (design 08-04). Positions in the row. */
    std::function<void (int source)> onConnectStarted;
    std::function<void (int source, juce::Point<float> position)> onConnectMoved;
    std::function<void (int source, juce::Point<float> position)> onConnectEnded;

    /** Centre of a source's dot, in the row (where the connection line starts). */
    juce::Point<float> getDotPosition (int source) const;

    // For the page and the tests.
    PillButton& getAddButton() noexcept { return addButton; }
    int getNumChips() const noexcept { return (int) chips.size(); }
    juce::Component& getChip (int index) const;
    int getChipSource (int index) const;
    juce::Component* findChip (int source) const;
    juce::String getHint() const;

    /** Removes a source and every connection it feeds (the chip's right-click menu). */
    void removeSource (int source);

    static constexpr int labelWidth = 84;
    static constexpr int chipWidth = 190;
    static constexpr int chipGap = 8;
    static constexpr int addWidth = 110;

    void paint (juce::Graphics&) override;
    void resized() override;

private:
    class Chip;

    void rebuildChips();

    PMelodiesProcessor& processor;
    SatModulationStore& store;
    PillButton addButton;
    std::vector<std::unique_ptr<Chip>> chips;
    std::vector<int> shownSources;
    int selected = -1;
    juce::Rectangle<int> labelArea, hintArea;
};

/**
    Options of "+ Modulación" (designs 08-02 and 08-10): envelope follower or envelope generator,
    with a line saying what each one does. A kind already at 4 is greyed out.
*/
class AddSourceMenu final : public juce::Component
{
public:
    AddSourceMenu();

    void setAvailable (bool follower, bool generator);
    bool isAvailable (bool generator) const noexcept { return generator ? generatorAvailable : followerAvailable; }

    std::function<void (bool generator)> onChoose;
    std::function<void()> onClose;

    /** Bounds of item 0 (follower) or 1 (generator). */
    juce::Rectangle<int> getItemBounds (int item) const;

    static constexpr int width = 350;
    static constexpr int itemHeight = 44;
    static constexpr int menuHeight = 4 + 2 * itemHeight + 9 + 22 + 4;

    void paint (juce::Graphics&) override;
    void mouseMove (const juce::MouseEvent&) override;
    void mouseExit (const juce::MouseEvent&) override;
    void mouseUp (const juce::MouseEvent&) override;
    bool keyPressed (const juce::KeyPress&) override;

private:
    int itemAt (juce::Point<int> position) const;

    bool followerAvailable = true;
    bool generatorAvailable = true;
    int hovered = -1;
};

} // namespace pm::ui
