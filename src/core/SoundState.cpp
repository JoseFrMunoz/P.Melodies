// SPDX-License-Identifier: AGPL-3.0-or-later
// Copyright (C) 2026 JoseFrMunoz
// This file is part of P.Melodies. See LICENSE for the full license text.

#include "core/SoundState.h"

#include "PluginProcessor.h"

#include <map>

namespace pm::sound
{

bool isSoundParameter (const juce::String& parameterId)
{
    return ! param::isExcludedFromPresets (parameterId);
}

namespace
{
template <typename Fn>
void forEachSoundParameter (PMelodiesProcessor& processor, Fn&& fn)
{
    for (auto* p : processor.getParameters())
        if (auto* ranged = dynamic_cast<juce::RangedAudioParameter*> (p))
            if (isSoundParameter (ranged->getParameterID()))
                fn (*ranged);
}
} // namespace

juce::ValueTree capture (PMelodiesProcessor& processor)
{
    juce::ValueTree sound (soundType);
    sound.setProperty (chainOrderProperty, chain::toText (processor.getChainOrder()), nullptr);

    forEachSoundParameter (processor, [&] (juce::RangedAudioParameter& p)
                           {
                               juce::ValueTree entry (paramType);
                               entry.setProperty (idProperty, p.getParameterID(), nullptr);
                               entry.setProperty (valueProperty, p.convertFrom0to1 (p.getValue()), nullptr);
                               sound.appendChild (entry, nullptr);
                           });

    sound.appendChild (SatModulationStore::toTree (processor.getSatModulation().get()), nullptr);
    return sound;
}

juce::ValueTree upgraded (const juce::ValueTree& sound)
{
    auto copy = sound.createCopy();
    param::migrateLegacyEqCharacter (copy, idProperty, valueProperty);
    return copy;
}

void apply (PMelodiesProcessor& processor, const juce::ValueTree& original)
{
    const auto sound = upgraded (original);
    std::map<juce::String, float> values;
    for (const auto& entry : sound)
        if (entry.hasType (paramType))
            values[entry.getProperty (idProperty).toString()] = (float) entry.getProperty (valueProperty);

    forEachSoundParameter (processor, [&] (juce::RangedAudioParameter& p)
                           {
                               const auto found = values.find (p.getParameterID());
                               const auto normalised = found != values.end()
                                                           ? p.convertTo0to1 (p.getNormalisableRange().snapToLegalValue (found->second))
                                                           : p.getDefaultValue();
                               if (! juce::approximatelyEqual (p.getValue(), normalised))
                               {
                                   p.beginChangeGesture();
                                   p.setValueNotifyingHost (normalised);
                                   p.endChangeGesture();
                               }
                           });

    processor.setChainOrder (chain::fromText (sound.getProperty (chainOrderProperty).toString()));
    processor.getSatModulation().set (SatModulationStore::fromTree (sound.getChildWithName (SatModulationStore::treeType)));
}

bool isSameSound (const juce::ValueTree& a, const juce::ValueTree& b)
{
    if (a.getProperty (chainOrderProperty).toString() != b.getProperty (chainOrderProperty).toString())
        return false;

    std::map<juce::String, juce::var> valuesA, valuesB;
    for (const auto& entry : a)
        if (entry.hasType (paramType))
            valuesA[entry.getProperty (idProperty).toString()] = entry.getProperty (valueProperty);
    for (const auto& entry : b)
        if (entry.hasType (paramType))
            valuesB[entry.getProperty (idProperty).toString()] = entry.getProperty (valueProperty);
    if (valuesA.size() != valuesB.size())
        return false;
    for (const auto& [id, value] : valuesA)
    {
        const auto other = valuesB.find (id);
        if (other == valuesB.end() || ! juce::approximatelyEqual ((float) value, (float) other->second))
            return false;
    }

    return SatModulationStore::fromTree (a.getChildWithName (SatModulationStore::treeType))
           == SatModulationStore::fromTree (b.getChildWithName (SatModulationStore::treeType));
}

} // namespace pm::sound
