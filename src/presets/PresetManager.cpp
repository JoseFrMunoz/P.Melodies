// SPDX-License-Identifier: AGPL-3.0-or-later
// Copyright (C) 2026 JoseFrMunoz
// This file is part of P.Melodies. See LICENSE for the full license text.

#include "presets/PresetManager.h"

#include "PluginProcessor.h"
#include "core/SoundState.h"
#include "ui/Preferences.h"

#include <map>

namespace pm::presets
{

Manager::Manager (PMelodiesProcessor& p, juce::File userFolder) : processor (p), library (std::move (userFolder))
{
    for (auto* parameter : processor.getParameters())
        if (auto* ranged = dynamic_cast<juce::RangedAudioParameter*> (parameter))
            if (sound::isSoundParameter (ranged->getParameterID()))
                soundParameters.push_back (ranged);
}

juce::String Manager::allFilter() { return "Todos"; }
juce::String Manager::favouritesFilter() { return "Favoritos"; }

juce::String Manager::getCurrentName() const
{
    return processor.getState().state.getProperty (presetNameProperty, "Por defecto").toString();
}

juce::String Manager::getCurrentCategory() const
{
    return processor.getState().state.getProperty (presetCategoryProperty, category::init).toString();
}

juce::String Manager::getCurrentKey() const
{
    return processor.getState().state.getProperty (presetKeyProperty, "factory/Init/Por defecto").toString();
}

void Manager::setCurrent (const Preset& preset, const juce::ValueTree& sound)
{
    auto& root = processor.getState().state;
    root.setProperty (presetKeyProperty, preset.key(), nullptr);
    root.setProperty (presetNameProperty, preset.name, nullptr);
    root.setProperty (presetCategoryProperty, preset.category, nullptr);
    reference = fingerprintOf (sound);
    referenceKey = preset.key();
}

bool Manager::load (const Preset& preset)
{
    const auto sound = library.loadSound (preset);
    if (! sound.isValid())
        return false;

    processor.getHistory().recordAction ([this, &sound] { sound::apply (processor, sound); }, true);
    setCurrent (preset, sound);
    return true;
}

Library::SaveResult Manager::saveAs (const juce::String& name, const juce::String& categoryName, bool overwrite)
{
    const auto sound = sound::capture (processor);
    const auto result = library.save (name, categoryName, sound, overwrite);
    if (result == Library::SaveResult::saved)
        for (const auto& p : library.getPresets())
            if (! p.factory && p.name.equalsIgnoreCase (name.trim()))
                setCurrent (p, sound);
    return result;
}

bool Manager::importAndLoad (const juce::File& file)
{
    const auto key = library.import (file);
    if (key.isEmpty())
        return false;
    if (const auto* preset = library.find (key))
        return load (*preset);
    return false;
}

Manager::Fingerprint Manager::fingerprintOfCurrent() const
{
    Fingerprint f;
    f.values.reserve (soundParameters.size());
    for (auto* p : soundParameters)
        f.values.push_back (p->getValue());
    f.chainOrder = chain::toText (processor.getChainOrder());
    f.modulation = SatModulationStore::toTree (processor.getSatModulation().get()).toXmlString();
    return f;
}

Manager::Fingerprint Manager::fingerprintOf (const juce::ValueTree& original) const
{
    const auto sound = sound::upgraded (original);
    std::map<juce::String, float> values;
    for (const auto& entry : sound)
        if (entry.hasType (sound::paramType))
            values[entry.getProperty (sound::idProperty).toString()] = (float) entry.getProperty (sound::valueProperty);

    // The same reading as sound::apply(): defaults for what is missing, clamped values.
    Fingerprint f;
    for (auto* p : soundParameters)
    {
        const auto found = values.find (p->getParameterID());
        f.values.push_back (found != values.end() ? p->convertTo0to1 (p->getNormalisableRange().snapToLegalValue (found->second))
                                                  : p->getDefaultValue());
    }
    f.chainOrder = chain::toText (chain::fromText (sound.getProperty (sound::chainOrderProperty).toString()));
    f.modulation = SatModulationStore::toTree (SatModulationStore::fromTree (sound.getChildWithName (SatModulationStore::treeType)))
                       .toXmlString();
    return f;
}

bool Manager::isModified()
{
    // After a project is reopened, the reference is read again from the preset.
    if (! reference.has_value() || referenceKey != getCurrentKey())
    {
        const auto* preset = library.find (getCurrentKey());
        if (preset == nullptr)
            return false;
        reference = fingerprintOf (library.loadSound (*preset));
        referenceKey = getCurrentKey();
    }

    const auto current = fingerprintOfCurrent();
    if (current.chainOrder != reference->chainOrder || current.modulation != reference->modulation)
        return true;
    for (size_t i = 0; i < current.values.size(); ++i)
        if (std::abs (current.values[i] - reference->values[i]) > 1.0e-5f)
            return true;
    return false;
}

bool Manager::matches (const Preset& preset, const juce::String& categoryName, const juce::String& search) const
{
    const auto inCategory = categoryName == allFilter() || (categoryName == favouritesFilter() && isFavourite (preset))
                            || preset.category == categoryName || (categoryName == category::mine() && ! preset.factory);
    if (! inCategory)
        return false;

    const auto words = juce::StringArray::fromTokens (search, true);
    for (const auto& word : words)
        if (! preset.name.containsIgnoreCase (word) && ! preset.category.containsIgnoreCase (word))
            return false;
    return true;
}

std::vector<const Preset*> Manager::visiblePresets() const
{
    std::vector<const Preset*> result;
    for (const auto& preset : library.getPresets())
        if (matches (preset, filterCategory, searchText))
            result.push_back (&preset);
    return result;
}

bool Manager::step (int direction)
{
    const auto visible = visiblePresets();
    if (visible.empty())
        return false;

    int index = -1;
    for (size_t i = 0; i < visible.size(); ++i)
        if (visible[i]->key() == getCurrentKey())
            index = (int) i;

    const auto count = (int) visible.size();
    const auto next = index < 0 ? (direction > 0 ? 0 : count - 1) : ((index + direction) % count + count) % count;
    return load (*visible[(size_t) next]);
}

bool Manager::isFavourite (const Preset& preset) { return ui::Preferences::get().getFavourites().contains (preset.key()); }

void Manager::setFavourite (const Preset& preset, bool favourite)
{
    auto favourites = ui::Preferences::get().getFavourites();
    if (favourite)
        favourites.addIfNotAlreadyThere (preset.key());
    else
        favourites.removeString (preset.key());
    ui::Preferences::get().setFavourites (favourites);
}

} // namespace pm::presets
