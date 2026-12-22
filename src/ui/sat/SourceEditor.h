// SPDX-License-Identifier: AGPL-3.0-or-later
// Copyright (C) 2026 JoseFrMunoz
// This file is part of P.Melodies. See LICENSE for the full license text.

#pragma once

#include "modules/sat/SatModulation.h"
#include "ui/components/Buttons.h"
#include "ui/components/Dropdown.h"
#include "ui/components/HoldToggleButton.h"
#include "ui/components/Knob.h"
#include "ui/components/SegmentedSelector.h"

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

/**
    Floating editor of one modulation source, over the band display (designs 08-02 and 08-03).

    Header (both kinds): its dot and name, what it listens to (ESCUCHA / DISPARO), its mode
    (MODO Envolvente | Transitorio) or range (RANGO Normal | Sustain neutro), «Escuchar» (hear
    what the source hears, §12 answer 4) and ×.

    - Envelope follower: a graph of the last 2 s (what it hears, grey; what it sends, in its
      colour) and the Attack and Release knobs.
    - Envelope generator: Threshold with a meter of the level it hears around it, the envelope
      with handles (points: times and sustain; middle dots: slopes) and the values, which are
      dragged up and down or typed with a double click, as in the band's mini panel.

    Everything is written to the store (SatModulationStore): it is saved with the session and is
    not automatable (§12 answer 11).
*/
class SourceEditor final : public juce::Component
{
public:
    /** numBands: how many bands there are now (for the input list). */
    SourceEditor (PMelodiesProcessor& processor, int source, std::function<int()> numBands);
    ~SourceEditor() override;

    int getSource() const noexcept { return source; }

    /** 30 times a second: values changed elsewhere, the graphs, the bands in the input list. */
    void refresh();

    /** × was clicked. The page deletes the editor. */
    std::function<void()> onClose;

    static constexpr int width = 600;
    static constexpr int height = 156;

    // For the tests.
    Dropdown& getInputDropdown() noexcept { return input; }
    SegmentedSelector& getModeSelector() noexcept { return mode; }
    HoldToggleButton& getListenButton() noexcept;
    IconButton& getCloseButton() noexcept { return close; }
    Knob* findKnob (const juce::String& label) const;
    juce::Component& getGraph() noexcept { return *graph; }

    /** Handles of the generator's envelope: the end of each stage, then the middle of each curved stage. */
    enum GeneratorHandle
    {
        delayEnd,
        attackEnd,
        decayEnd,
        releaseStart,
        holdEnd,
        releaseEnd,
        attackSlope,
        decaySlope,
        releaseSlope
    };

    /** Where a handle of the generator's envelope is, in the graph (generators only). */
    juce::Point<float> getHandlePosition (GeneratorHandle handle) const;

    void paint (juce::Graphics&) override;
    void resized() override;
    void lookAndFeelChanged() override;

private:
    class ListenButton;
    class FollowerGraph;
    class GeneratorGraph;

    struct ValueSpec;
    void addKnob (const ValueSpec& spec, Knob::Style style);
    void edit (const std::function<void (sat::mod::Settings&)>& change);
    sat::mod::Follower follower() const;
    sat::mod::Generator generator() const;
    void refreshInputs();

    PMelodiesProcessor& processor;
    SatModulationStore& store;
    const int source;
    const bool isGenerator;
    std::function<int()> numBands;

    Dropdown input;
    SegmentedSelector mode;
    std::unique_ptr<ListenButton> listen;
    IconButton close;
    std::unique_ptr<juce::Component> graph;
    std::vector<std::unique_ptr<Knob>> knobs;
    std::vector<juce::String> knobLabels;
    Knob* threshold = nullptr;

    int shownBands = -1;
    juce::Rectangle<int> nameArea, inputLabel, modeLabel;
    float shownInputDb = -100.0f;
};

} // namespace pm::ui
