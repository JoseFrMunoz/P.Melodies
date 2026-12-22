// SPDX-License-Identifier: AGPL-3.0-or-later
// Copyright (C) 2026 JoseFrMunoz
// This file is part of P.Melodies. See LICENSE for the full license text.

#include "ui/Preferences.h"

#include <algorithm>

namespace pm::ui
{

namespace
{
const juce::String themeKey ("theme"), scaleKey ("windowScale"), tooltipsKey ("tooltips"), favouritesKey ("favourites");

juce::File defaultFile()
{
    return juce::File::getSpecialLocation (juce::File::userApplicationDataDirectory)
        .getChildFile ("P.Melodies")
        .getChildFile ("preferences.xml");
}

juce::InterProcessLock& fileLock()
{
    // Several hosts (or a host that runs plugins in separate processes) may write at once.
    static juce::InterProcessLock lock ("P.Melodies-preferences");
    return lock;
}
} // namespace

Preferences& Preferences::get()
{
    static Preferences instance;
    return instance;
}

Preferences::Preferences() { open (defaultFile()); }

void Preferences::useFileForTesting (const juce::File& newFile) { get().open (newFile); }

void Preferences::open (const juce::File& newFile)
{
    file = newFile;
    juce::PropertiesFile::Options options;
    options.storageFormat = juce::PropertiesFile::storeAsXML;
    options.millisecondsBeforeSaving = -1; // saved explicitly on every change
    options.processLock = &fileLock();
    properties = std::make_unique<juce::PropertiesFile> (file, options);
}

void Preferences::setValue (const juce::String& key, const juce::var& value)
{
    if (properties->getValue (key) == value.toString() && properties->containsKey (key))
        return;

    properties->setValue (key, value);
    properties->saveIfNeeded();
    listeners.call ([] (Listener& l) { l.preferencesChanged(); });
}

juce::String Preferences::getThemeKey() const { return properties->getValue (themeKey, "dark"); }

void Preferences::setThemeKey (const juce::String& key) { setValue (themeKey, key); }

int Preferences::getWindowScalePercent() const
{
    const auto stored = properties->getIntValue (scaleKey, 100);
    return std::find (std::begin (windowScales), std::end (windowScales), stored) != std::end (windowScales) ? stored : 100;
}

void Preferences::setWindowScalePercent (int percent)
{
    if (std::find (std::begin (windowScales), std::end (windowScales), percent) != std::end (windowScales))
        setValue (scaleKey, percent);
}

bool Preferences::areTooltipsEnabled() const { return properties->getBoolValue (tooltipsKey, true); }

void Preferences::setTooltipsEnabled (bool enabled) { setValue (tooltipsKey, enabled); }

juce::StringArray Preferences::getFavourites() const
{
    const auto text = properties->getValue (favouritesKey);
    return text.isEmpty() ? juce::StringArray() : juce::StringArray::fromLines (text);
}

void Preferences::setFavourites (const juce::StringArray& keys) { setValue (favouritesKey, keys.joinIntoString ("\n")); }

} // namespace pm::ui
