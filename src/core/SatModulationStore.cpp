// SPDX-License-Identifier: AGPL-3.0-or-later
// Copyright (C) 2026 JoseFrMunoz
// This file is part of P.Melodies. See LICENSE for the full license text.

#include "core/SatModulationStore.h"

#include <cmath>

namespace pm
{

using namespace sat::mod;

namespace
{
const juce::Identifier indexProperty { "index" };
const juce::Identifier inputProperty { "input" };
const juce::Identifier modeProperty { "mode" };
const juce::Identifier rangeProperty { "range" };
const juce::Identifier attackProperty { "attack" };
const juce::Identifier releaseProperty { "release" };
const juce::Identifier thresholdProperty { "threshold" };
const juce::Identifier delayProperty { "delay" };
const juce::Identifier decayProperty { "decay" };
const juce::Identifier sustainProperty { "sustain" };
const juce::Identifier holdProperty { "hold" };
const juce::Identifier attackSlopeProperty { "attackSlope" };
const juce::Identifier decaySlopeProperty { "decaySlope" };
const juce::Identifier releaseSlopeProperty { "releaseSlope" };
const juce::Identifier sourceProperty { "source" };
const juce::Identifier targetProperty { "target" };
const juce::Identifier bandProperty { "band" };
const juce::Identifier fieldProperty { "field" };
const juce::Identifier targetIndexProperty { "targetIndex" }; // crossover or slot (1-based)
const juce::Identifier amountProperty { "amount" };
const juce::Identifier invertedProperty { "inverted" };
const juce::Identifier enabledProperty { "enabled" };

constexpr std::array<const char*, numBandTargets> fieldNames { "drive", "mix", "feedback", "feedbackFrequency", "dynamics",
                                                               "low",   "mid", "high",     "presence",          "level" };

// Inputs and sources are saved as text, so the saved state does not depend on the enum order.
juce::String inputName (int input)
{
    if (input == inputMain)
        return "main";
    if (input == inputSidechain)
        return "sidechain";
    return "band" + juce::String (input - inputBand0 + 1);
}

int inputFromName (const juce::String& name)
{
    if (name == "sidechain")
        return inputSidechain;
    if (name.startsWith ("band"))
    {
        const auto band = name.substring (4).getIntValue() - 1;
        if (band >= 0 && band < maxBands)
            return bandInput (band);
    }
    return inputMain;
}

juce::String sourceId (int source)
{
    return isFollower (source) ? "follower" + juce::String (source + 1) : "generator" + juce::String (source - maxFollowers + 1);
}

int sourceFromId (const juce::String& id)
{
    if (id.startsWith ("follower"))
    {
        const auto n = id.substring (8).getIntValue() - 1;
        return n >= 0 && n < maxFollowers ? followerSource (n) : -1;
    }
    if (id.startsWith ("generator"))
    {
        const auto n = id.substring (9).getIntValue() - 1;
        return n >= 0 && n < maxGenerators ? generatorSource (n) : -1;
    }
    return -1;
}

float number (const juce::ValueTree& tree, const juce::Identifier& property, float fallback)
{
    const auto& value = tree.getProperty (property);
    if (value.isVoid())
        return fallback;
    const auto x = (float) (double) value;
    return std::isfinite (x) ? x : fallback;
}

bool flag (const juce::ValueTree& tree, const juce::Identifier& property, bool fallback)
{
    const auto& value = tree.getProperty (property);
    return value.isVoid() ? fallback : (bool) value;
}

int integer (const juce::ValueTree& tree, const juce::Identifier& property, int fallback)
{
    const auto& value = tree.getProperty (property);
    return value.isVoid() ? fallback : (int) value;
}
} // namespace

SatModulationStore::SatModulationStore (juce::ValueTree& stateRoot) : root (stateRoot)
{
    root.addListener (this);
    sync();
}

SatModulationStore::~SatModulationStore()
{
    root.removeListener (this);
}

juce::ValueTree SatModulationStore::modulationTree() const
{
    return root.getChildWithName (treeType);
}

Settings SatModulationStore::fromTree (const juce::ValueTree& tree)
{
    Settings s;
    if (! tree.isValid())
        return s;

    for (const auto& child : tree)
    {
        if (child.hasType (followerType))
        {
            const auto f = integer (child, indexProperty, 0) - 1;
            if (f < 0 || f >= maxFollowers || s.followers[(size_t) f].exists)
                continue;
            auto& follower = s.followers[(size_t) f];
            follower.exists = true;
            follower.input = inputFromName (child.getProperty (inputProperty).toString());
            follower.transient = child.getProperty (modeProperty).toString() == "transient";
            follower.attackMs = number (child, attackProperty, follower.attackMs);
            follower.releaseMs = number (child, releaseProperty, follower.releaseMs);
        }
        else if (child.hasType (generatorType))
        {
            const auto g = integer (child, indexProperty, 0) - 1;
            if (g < 0 || g >= maxGenerators || s.generators[(size_t) g].exists)
                continue;
            auto& generator = s.generators[(size_t) g];
            generator.exists = true;
            generator.input = inputFromName (child.getProperty (inputProperty).toString());
            generator.neutralSustain = child.getProperty (rangeProperty).toString() == "neutralSustain";
            generator.thresholdDb = number (child, thresholdProperty, generator.thresholdDb);
            generator.delayMs = number (child, delayProperty, generator.delayMs);
            generator.attackMs = number (child, attackProperty, generator.attackMs);
            generator.decayMs = number (child, decayProperty, generator.decayMs);
            generator.sustain = number (child, sustainProperty, generator.sustain);
            generator.holdMs = number (child, holdProperty, generator.holdMs);
            generator.releaseMs = number (child, releaseProperty, generator.releaseMs);
            generator.attackSlope = number (child, attackSlopeProperty, 0.0f);
            generator.decaySlope = number (child, decaySlopeProperty, 0.0f);
            generator.releaseSlope = number (child, releaseSlopeProperty, 0.0f);
        }
    }

    for (const auto& child : tree)
    {
        if (! child.hasType (slotType))
            continue;
        const auto k = integer (child, indexProperty, 0) - 1;
        if (k < 0 || k >= maxSlots || s.slots[(size_t) k].exists)
            continue;

        Slot slot;
        slot.exists = true;
        slot.source = sourceFromId (child.getProperty (sourceProperty).toString());
        const auto kind = child.getProperty (targetProperty).toString();
        if (kind == "band")
        {
            const auto field = juce::String (child.getProperty (fieldProperty).toString());
            auto f = -1;
            for (int i = 0; i < numBandTargets; ++i)
                if (field == fieldNames[(size_t) i])
                    f = i;
            slot.target = { f >= 0 ? TargetKind::band : TargetKind::none, integer (child, bandProperty, 0) - 1, juce::jmax (0, f), 0 };
        }
        else if (kind == "crossover")
        {
            slot.target = Target::forCrossover (integer (child, targetIndexProperty, 0) - 1);
        }
        else if (kind == "slot")
        {
            slot.target = Target::forSlot (integer (child, targetIndexProperty, 0) - 1);
        }
        slot.amount = number (child, amountProperty, slot.amount);
        slot.inverted = flag (child, invertedProperty, false);
        slot.enabled = flag (child, enabledProperty, true);
        if (slot.source >= 0)
            s.slots[(size_t) k] = slot;
    }

    s.sanitise();
    return s;
}

juce::ValueTree SatModulationStore::toTree (const Settings& settings)
{
    juce::ValueTree tree (treeType);

    for (int f = 0; f < maxFollowers; ++f)
    {
        const auto& follower = settings.followers[(size_t) f];
        if (! follower.exists)
            continue;
        juce::ValueTree child (followerType);
        child.setProperty (indexProperty, f + 1, nullptr);
        child.setProperty (inputProperty, inputName (follower.input), nullptr);
        child.setProperty (modeProperty, follower.transient ? "transient" : "envelope", nullptr);
        child.setProperty (attackProperty, follower.attackMs, nullptr);
        child.setProperty (releaseProperty, follower.releaseMs, nullptr);
        tree.appendChild (child, nullptr);
    }

    for (int g = 0; g < maxGenerators; ++g)
    {
        const auto& generator = settings.generators[(size_t) g];
        if (! generator.exists)
            continue;
        juce::ValueTree child (generatorType);
        child.setProperty (indexProperty, g + 1, nullptr);
        child.setProperty (inputProperty, inputName (generator.input), nullptr);
        child.setProperty (rangeProperty, generator.neutralSustain ? "neutralSustain" : "normal", nullptr);
        child.setProperty (thresholdProperty, generator.thresholdDb, nullptr);
        child.setProperty (delayProperty, generator.delayMs, nullptr);
        child.setProperty (attackProperty, generator.attackMs, nullptr);
        child.setProperty (decayProperty, generator.decayMs, nullptr);
        child.setProperty (sustainProperty, generator.sustain, nullptr);
        child.setProperty (holdProperty, generator.holdMs, nullptr);
        child.setProperty (releaseProperty, generator.releaseMs, nullptr);
        child.setProperty (attackSlopeProperty, generator.attackSlope, nullptr);
        child.setProperty (decaySlopeProperty, generator.decaySlope, nullptr);
        child.setProperty (releaseSlopeProperty, generator.releaseSlope, nullptr);
        tree.appendChild (child, nullptr);
    }

    for (int k = 0; k < maxSlots; ++k)
    {
        const auto& slot = settings.slots[(size_t) k];
        if (! slot.exists)
            continue;
        juce::ValueTree child (slotType);
        child.setProperty (indexProperty, k + 1, nullptr);
        child.setProperty (sourceProperty, sourceId (slot.source), nullptr);
        switch (slot.target.kind)
        {
            case TargetKind::band:
                child.setProperty (targetProperty, "band", nullptr);
                child.setProperty (bandProperty, slot.target.band + 1, nullptr);
                child.setProperty (fieldProperty, fieldNames[(size_t) slot.target.field], nullptr);
                break;
            case TargetKind::crossover:
                child.setProperty (targetProperty, "crossover", nullptr);
                child.setProperty (targetIndexProperty, slot.target.index + 1, nullptr);
                break;
            case TargetKind::slot:
                child.setProperty (targetProperty, "slot", nullptr);
                child.setProperty (targetIndexProperty, slot.target.index + 1, nullptr);
                break;
            case TargetKind::none:
                continue;
        }
        child.setProperty (amountProperty, slot.amount, nullptr);
        child.setProperty (invertedProperty, slot.inverted, nullptr);
        child.setProperty (enabledProperty, slot.enabled, nullptr);
        tree.appendChild (child, nullptr);
    }

    return tree;
}

void SatModulationStore::set (const Settings& settings)
{
    auto sanitised = settings;
    sanitised.sanitise();

    {
        const juce::ScopedValueSetter<bool> guard (writing, true);
        auto existing = modulationTree();
        auto fresh = toTree (sanitised);
        if (existing.isValid())
            existing.copyPropertiesAndChildrenFrom (fresh, nullptr);
        else
            root.appendChild (fresh, nullptr);
    }

    sync();
}

void SatModulationStore::edit (const std::function<void (Settings&)>& change)
{
    if (beforeEdit)
        beforeEdit();
    auto settings = current;
    change (settings);
    set (settings);
}

void SatModulationStore::sync()
{
    current = fromTree (modulationTree());
    toAudio.write (current);
    if (onChange)
        onChange();
}

void SatModulationStore::valueTreePropertyChanged (juce::ValueTree& tree, const juce::Identifier&)
{
    if (! writing && (tree.hasType (treeType) || tree.getParent().hasType (treeType)))
        sync();
}

void SatModulationStore::valueTreeChildAdded (juce::ValueTree& parent, juce::ValueTree& child)
{
    if (! writing && (parent.hasType (treeType) || child.hasType (treeType)))
        sync();
}

void SatModulationStore::valueTreeChildRemoved (juce::ValueTree& parent, juce::ValueTree& child, int)
{
    if (! writing && (parent.hasType (treeType) || child.hasType (treeType)))
        sync();
}

void SatModulationStore::valueTreeRedirected (juce::ValueTree&)
{
    sync(); // a project or preset was loaded
}

} // namespace pm
