// SPDX-License-Identifier: AGPL-3.0-or-later
// Copyright (C) 2026 JoseFrMunoz
// This file is part of P.Melodies. See LICENSE for the full license text.

#pragma once

#include "dsp/TripleBuffer.h"
#include "modules/sat/SatModulation.h"

#include <juce_data_structures/juce_data_structures.h>

#include <functional>

namespace pm
{

/**
    The saturation's modulation as the plugin state holds it (§12, «Saturación: modulación»).

    - It lives in the state tree as a "SatModulation" child (sources and slots), so it is saved
      with the project and, from phase 5, with presets, A/B and undo. It is not made of plugin
      parameters: FL Studio's automation list and the existing projects do not change.
    - The interface edits it here (message thread). Every change, also a state loaded by the host,
      is parsed into a plain struct (sanitised: whatever the saved text says, the result is
      valid) and handed to the audio thread without locks through a triple buffer.
*/
class SatModulationStore : private juce::ValueTree::Listener
{
public:
    static inline const juce::Identifier treeType { "SatModulation" };
    static inline const juce::Identifier followerType { "Follower" };
    static inline const juce::Identifier generatorType { "Generator" };
    static inline const juce::Identifier slotType { "Slot" };

    /**
        Reads and writes the modulation inside `root`: the plugin state tree object itself (the
        one AudioProcessorValueTreeState keeps), so a loaded state is noticed when it replaces it.
    */
    explicit SatModulationStore (juce::ValueTree& root);
    ~SatModulationStore() override;

    /** Current settings (message thread). */
    const sat::mod::Settings& get() const noexcept { return current; }

    /** Replaces the settings (message thread): sanitised, written to the tree, sent to the audio. */
    void set (const sat::mod::Settings& settings);

    /** Edits a copy of the settings and stores it (message thread). */
    void edit (const std::function<void (sat::mod::Settings&)>& change);

    /** The latest settings, for the audio thread (one reader). */
    const sat::mod::Settings& readForAudio() noexcept { return toAudio.read(); }

    /** Called after every change, whatever its origin (message thread). */
    std::function<void()> onChange;

    /** Called before every edit() (an edit from the interface): the undo history opens a step. */
    std::function<void()> beforeEdit;

    /** Tree ↔ settings, for the store and the tests. */
    static sat::mod::Settings fromTree (const juce::ValueTree& tree);
    static juce::ValueTree toTree (const sat::mod::Settings& settings);

private:
    void sync();
    juce::ValueTree modulationTree() const;

    void valueTreePropertyChanged (juce::ValueTree& tree, const juce::Identifier& property) override;
    void valueTreeChildAdded (juce::ValueTree& parent, juce::ValueTree& child) override;
    void valueTreeChildRemoved (juce::ValueTree& parent, juce::ValueTree& child, int index) override;
    void valueTreeRedirected (juce::ValueTree& tree) override;

    juce::ValueTree& root;
    sat::mod::Settings current;
    dsp::TripleBuffer<sat::mod::Settings> toAudio;
    bool writing = false;
};

} // namespace pm
