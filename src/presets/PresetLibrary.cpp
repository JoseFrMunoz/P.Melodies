// SPDX-License-Identifier: AGPL-3.0-or-later
// Copyright (C) 2026 JoseFrMunoz
// This file is part of P.Melodies. See LICENSE for the full license text.

#include "presets/PresetLibrary.h"

#include "Version.h"
#include "core/SoundState.h"
#include "presets/FactoryPresets.h"

#include <algorithm>

namespace pm::presets
{

namespace category
{
juce::String melody() { return juce::String (juce::CharPointer_UTF8 ("Melod\xc3\xad" "a")); }
juce::String drumBus() { return juce::String (juce::CharPointer_UTF8 ("Bus de bater\xc3\xad" "a")); }
juce::String mine() { return juce::String (juce::CharPointer_UTF8 ("M\xc3\xados")); }

juce::StringArray forSaving() { return { voice, bass808, melody(), drumBus(), mine() }; }
juce::StringArray all() { return { init, voice, bass808, melody(), drumBus(), mine() }; }
} // namespace category

namespace
{
const juce::Identifier formatVersionProperty ("formatVersion");
const juce::Identifier nameProperty ("name");
const juce::Identifier categoryProperty ("category");
const juce::Identifier pluginVersionProperty ("pluginVersion");

juce::ValueTree readPresetFile (const juce::File& file)
{
    if (auto xml = juce::XmlDocument::parse (file))
    {
        auto tree = juce::ValueTree::fromXml (*xml);
        if (tree.hasType (fileType))
            return tree;
    }
    return {};
}

juce::String validCategory (const juce::String& text)
{
    return category::forSaving().contains (text) ? text : category::mine();
}
} // namespace

juce::String Preset::key() const { return juce::String (factory ? "factory/" : "user/") + category + "/" + name; }

juce::ValueTree makePresetTree (const juce::String& name, const juce::String& categoryName, const juce::ValueTree& sound)
{
    juce::ValueTree tree (fileType);
    tree.setProperty (formatVersionProperty, formatVersion, nullptr);
    tree.setProperty (nameProperty, name, nullptr);
    tree.setProperty (categoryProperty, categoryName, nullptr);
    tree.setProperty (pluginVersionProperty, info::versionString, nullptr);
    tree.appendChild (sound.createCopy(), nullptr);
    return tree;
}

Library::Library (juce::File folder) : userFolder (std::move (folder)) { rescan(); }

juce::File Library::defaultUserFolder()
{
    return juce::File::getSpecialLocation (juce::File::userDocumentsDirectory).getChildFile ("P.Melodies").getChildFile ("Presets");
}

juce::String Library::fileNameFor (const juce::String& name)
{
    return juce::File::createLegalFileName (name.trim()).trim();
}

void Library::rescan()
{
    presets.clear();
    for (const auto& factory : factoryPresets())
        presets.push_back ({ factory.name, factory.category, true, {} });

    std::vector<Preset> user;
    for (const auto& file : userFolder.findChildFiles (juce::File::findFiles, false, "*" + fileExtension))
    {
        const auto tree = readPresetFile (file);
        if (! tree.isValid())
            continue;
        auto name = tree.getProperty (nameProperty).toString().trim();
        if (name.isEmpty())
            name = file.getFileNameWithoutExtension();
        user.push_back ({ name, validCategory (tree.getProperty (categoryProperty).toString()), false, file });
    }
    std::sort (user.begin(), user.end(), [] (const Preset& a, const Preset& b) { return a.name.compareNatural (b.name) < 0; });
    presets.insert (presets.end(), user.begin(), user.end());
}

const Preset* Library::find (const juce::String& key) const
{
    for (const auto& preset : presets)
        if (preset.key() == key)
            return &preset;
    return nullptr;
}

juce::ValueTree Library::loadSound (const Preset& preset) const
{
    if (preset.factory)
    {
        for (const auto& factory : factoryPresets())
            if (factory.name == preset.name && factory.category == preset.category)
                return factory.sound.createCopy();
        return {};
    }

    // A newer format (formatVersion > 1) is still read: unknown parts are ignored.
    return readPresetFile (preset.file).getChildWithName (sound::soundType);
}

bool Library::userPresetExists (const juce::String& name) const
{
    return std::any_of (presets.begin(), presets.end(),
                        [&] (const Preset& p) { return ! p.factory && p.name.equalsIgnoreCase (name.trim()); });
}

Library::SaveResult Library::save (const juce::String& rawName, const juce::String& categoryName, const juce::ValueTree& sound,
                                   bool overwrite)
{
    const auto name = rawName.trim();
    const auto fileName = fileNameFor (name);
    if (name.isEmpty() || fileName.isEmpty())
        return SaveResult::invalidName;

    if (userPresetExists (name) && ! overwrite)
        return SaveResult::nameExists;

    // Overwriting: the file of the existing preset with that name (it may have another spelling).
    auto file = userFolder.getChildFile (fileName + fileExtension);
    for (const auto& p : presets)
        if (! p.factory && p.name.equalsIgnoreCase (name))
            file = p.file;

    if (! userFolder.createDirectory())
        return SaveResult::failed;

    const auto xml = makePresetTree (name, validCategory (categoryName), sound).createXml();
    if (xml == nullptr || ! xml->writeTo (file))
        return SaveResult::failed;

    rescan();
    return SaveResult::saved;
}

juce::String Library::import (const juce::File& source)
{
    auto tree = readPresetFile (source);
    if (! tree.isValid() || ! tree.getChildWithName (sound::soundType).isValid())
        return {};

    auto name = tree.getProperty (nameProperty).toString().trim();
    if (name.isEmpty())
        name = source.getFileNameWithoutExtension();
    const auto base = name;
    for (int n = 2; userPresetExists (name); ++n)
        name = base + " " + juce::String (n);

    const auto categoryName = validCategory (tree.getProperty (categoryProperty).toString());
    if (save (name, categoryName, tree.getChildWithName (sound::soundType), false) != SaveResult::saved)
        return {};
    return Preset { name, categoryName, false, {} }.key();
}

} // namespace pm::presets
