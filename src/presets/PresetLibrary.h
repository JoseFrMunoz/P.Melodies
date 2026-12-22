// SPDX-License-Identifier: AGPL-3.0-or-later
// Copyright (C) 2026 JoseFrMunoz
// This file is part of P.Melodies. See LICENSE for the full license text.

#pragma once

#include <juce_data_structures/juce_data_structures.h>

#include <vector>

namespace pm::presets
{

/** Categories of the browser (spec §8.3), in display order. "Todos" and "Favoritos" are filters. */
namespace category
{
inline const juce::String init ("Init");
inline const juce::String voice ("Voz");
inline const juce::String bass808 ("808");
juce::String melody();   // "Melodía"
juce::String drumBus();  // "Bus de batería"
juce::String mine();     // "Míos"

/** The categories a user preset can be saved in: Voz, 808, Melodía, Bus de batería, Míos. */
juce::StringArray forSaving();
/** Every category of the browser after "Todos" and "Favoritos". */
juce::StringArray all();
} // namespace category

struct Preset
{
    juce::String name;
    juce::String category;
    bool factory = false;
    juce::File file; // user presets

    /** Stable identity, also for favourites: "factory/Init/Por defecto", "user/Melodía/Mi lead". */
    juce::String key() const;
};

/**
    A .pmpreset file: readable XML with a format version (spec §8.3).

        <PMelodiesPreset formatVersion="1" name="…" category="…" pluginVersion="…">
          <Sound …/>                                       (see core/SoundState.h)
        </PMelodiesPreset>
*/
inline constexpr int formatVersion = 1;
inline const juce::String fileExtension (".pmpreset");
inline const juce::Identifier fileType ("PMelodiesPreset");

juce::ValueTree makePresetTree (const juce::String& name, const juce::String& category, const juce::ValueTree& sound);

/**
    The presets: the factory ones, embedded and read-only, and the user's, one file each in
    Documents/P.Melodies/Presets. Message thread.
*/
class Library
{
public:
    explicit Library (juce::File userFolder = defaultUserFolder());

    static juce::File defaultUserFolder();

    /** Reads the user folder again (after saving, importing or a change made outside). */
    void rescan();

    /** Factory presets first (in their designed order), then the user's by name. */
    const std::vector<Preset>& getPresets() const noexcept { return presets; }
    const Preset* find (const juce::String& key) const;

    /** The sound of a preset; invalid if the file cannot be read. */
    juce::ValueTree loadSound (const Preset& preset) const;

    enum class SaveResult
    {
        saved,
        nameExists, // a user preset has that name: ask, then save with overwrite = true
        invalidName,
        failed
    };

    /**
        Saves a user preset. A name that a factory preset has is fine: the factory one stays and
        a user copy is created (P.P., phase 5 answer 3).
    */
    SaveResult save (const juce::String& name, const juce::String& category, const juce::ValueTree& sound, bool overwrite);

    /** Copies a .pmpreset into the user folder (renamed "Name 2"… if taken). Returns its key or empty. */
    juce::String import (const juce::File& file);

    /** True if a user preset has this name (ignoring case). */
    bool userPresetExists (const juce::String& name) const;

    juce::File getUserFolder() const { return userFolder; }

    /** File name for a preset name: characters a file system refuses are dropped. */
    static juce::String fileNameFor (const juce::String& name);

private:
    juce::File userFolder;
    std::vector<Preset> presets;
};

} // namespace pm::presets
