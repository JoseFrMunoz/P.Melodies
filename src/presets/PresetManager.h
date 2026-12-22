// SPDX-License-Identifier: AGPL-3.0-or-later
// Copyright (C) 2026 JoseFrMunoz
// This file is part of P.Melodies. See LICENSE for the full license text.

#pragma once

#include "presets/PresetLibrary.h"

#include <juce_audio_processors/juce_audio_processors.h>

#include <optional>
#include <vector>

namespace pm
{
class PMelodiesProcessor;
}

namespace pm::presets
{

/**
    The current preset of a plugin instance and the browser's filter (P.P.'s phase 5 answers 3
    and 4). The current preset's name and category are saved with the project; the sound it
    loaded is compared with the plugin's to show the "modified" asterisk. Message thread.
*/
class Manager
{
public:
    static inline const juce::Identifier presetKeyProperty { "presetKey" };
    static inline const juce::Identifier presetNameProperty { "presetName" };
    static inline const juce::Identifier presetCategoryProperty { "presetCategory" };

    Manager (PMelodiesProcessor& processor, juce::File userFolder = Library::defaultUserFolder());

    Library& getLibrary() noexcept { return library; }

    /** Loads a preset: one undo step; quality and clipper stay as they are. */
    bool load (const Preset& preset);

    /** Saves the current sound as a user preset and makes it the current one. */
    Library::SaveResult saveAs (const juce::String& name, const juce::String& category, bool overwrite);

    /** Imports a file and loads it. */
    bool importAndLoad (const juce::File& file);

    juce::String getCurrentName() const;
    juce::String getCurrentCategory() const;
    juce::String getCurrentKey() const;

    /** True when the sound differs from the one the current preset loaded. Cheap enough for a timer. */
    bool isModified();

    // Browser filter (interface state, not saved): category ("Todos", "Favoritos" or a category) and search text.
    static juce::String allFilter();        // "Todos"
    static juce::String favouritesFilter(); // "Favoritos"
    juce::String filterCategory = allFilter();
    juce::String searchText;

    /** The presets the browser shows now, in order. */
    std::vector<const Preset*> visiblePresets() const;
    bool matches (const Preset& preset, const juce::String& category, const juce::String& search) const;

    /** The next or previous one in the visible list, wrapping around (the header arrows). */
    bool step (int direction);

    static bool isFavourite (const Preset& preset);
    static void setFavourite (const Preset& preset, bool favourite);

private:
    struct Fingerprint
    {
        std::vector<float> values; // normalised sound parameters, in parameter order
        juce::String chainOrder;
        juce::String modulation;
        bool operator== (const Fingerprint&) const = default;
    };
    Fingerprint fingerprintOfCurrent() const;
    Fingerprint fingerprintOf (const juce::ValueTree& sound) const;
    void setCurrent (const Preset& preset, const juce::ValueTree& sound);

    PMelodiesProcessor& processor;
    Library library;
    std::vector<juce::RangedAudioParameter*> soundParameters;
    std::optional<Fingerprint> reference; // the sound the current preset loaded
    juce::String referenceKey;
};

} // namespace pm::presets
