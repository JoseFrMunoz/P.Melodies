// SPDX-License-Identifier: AGPL-3.0-or-later
// Copyright (C) 2026 JoseFrMunoz
// This file is part of P.Melodies. See LICENSE for the full license text.

#pragma once

#include <juce_data_structures/juce_data_structures.h>
#include <juce_events/juce_events.h>

namespace pm::ui
{

/**
    User preferences shared by every instance of the plugin (spec §8.3): look, window size and
    tooltips and favourite presets. They are not part of a project or a preset. Stored as XML in the user's
    application data folder (P.Melodies/preferences.xml) and written on every change.

    One object per process, shared through get(): an editor that changes a preference tells the
    other open editors at once, so they all switch together. Message thread only.
*/
class Preferences final
{
public:
    struct Listener
    {
        virtual ~Listener() = default;
        virtual void preferencesChanged() = 0;
    };

    static Preferences& get();

    /** Tests point the preferences to a scratch file so they never touch the real ones. */
    static void useFileForTesting (const juce::File& file);

    juce::String getThemeKey() const;
    void setThemeKey (const juce::String& key);

    /** Window size in percent of 1000 × 512: 75, 100, 125 or 150. */
    int getWindowScalePercent() const;
    void setWindowScalePercent (int percent);
    static constexpr int windowScales[] { 75, 100, 125, 150 };

    bool areTooltipsEnabled() const;
    void setTooltipsEnabled (bool enabled);

    /** Favourite presets (their keys), shared by every instance. */
    juce::StringArray getFavourites() const;
    void setFavourites (const juce::StringArray& keys);

    void addListener (Listener* l) { listeners.add (l); }
    void removeListener (Listener* l) { listeners.remove (l); }

    juce::File getFile() const { return file; }

private:
    Preferences();
    void open (const juce::File& newFile);
    void setValue (const juce::String& key, const juce::var& value);

    juce::File file;
    std::unique_ptr<juce::PropertiesFile> properties;
    juce::ListenerList<Listener> listeners;
};

} // namespace pm::ui
