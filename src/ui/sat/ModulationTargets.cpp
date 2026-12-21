// SPDX-License-Identifier: AGPL-3.0-or-later
// Copyright (C) 2026 JoseFrMunoz
// This file is part of P.Melodies. See LICENSE for the full license text.

#include "ui/sat/ModulationTargets.h"

#include "core/SatModulationStore.h"
#include "ui/sat/ModulationRow.h"
#include "ui/theme/Theme.h"

namespace pm::ui::modtarget
{

namespace
{
using namespace sat::mod;
using param::SatField;

juce::String text (const char* utf8) { return juce::String (juce::CharPointer_UTF8 (utf8)); }
} // namespace

std::optional<BandTarget> bandTargetOf (SatField field) noexcept
{
    switch (field)
    {
        case SatField::drive:             return BandTarget::drive;
        case SatField::mix:               return BandTarget::mix;
        case SatField::feedback:          return BandTarget::feedback;
        case SatField::feedbackFrequency: return BandTarget::feedbackFrequency;
        case SatField::dynamics:          return BandTarget::dynamics;
        case SatField::low:               return BandTarget::low;
        case SatField::mid:               return BandTarget::mid;
        case SatField::high:              return BandTarget::high;
        case SatField::presence:          return BandTarget::presence;
        case SatField::level:             return BandTarget::level;
        case SatField::style:
        case SatField::bypass:
        default:                          return std::nullopt;
    }
}

SatField fieldOf (BandTarget target) noexcept
{
    switch (target)
    {
        case BandTarget::drive:             return SatField::drive;
        case BandTarget::mix:               return SatField::mix;
        case BandTarget::feedback:          return SatField::feedback;
        case BandTarget::feedbackFrequency: return SatField::feedbackFrequency;
        case BandTarget::dynamics:          return SatField::dynamics;
        case BandTarget::low:               return SatField::low;
        case BandTarget::mid:               return SatField::mid;
        case BandTarget::high:              return SatField::high;
        case BandTarget::presence:          return SatField::presence;
        case BandTarget::level:             return SatField::level;
    }
    return SatField::drive;
}

juce::String fieldName (BandTarget target)
{
    switch (target)
    {
        case BandTarget::drive:             return "Drive";
        case BandTarget::mix:               return "Mix";
        case BandTarget::feedback:          return "Feedback";
        case BandTarget::feedbackFrequency: return "Frec. FB";
        case BandTarget::dynamics:          return "Dynamics";
        case BandTarget::low:               return "Graves";
        case BandTarget::mid:               return "Medios";
        case BandTarget::high:              return "Agudos";
        case BandTarget::presence:          return "Presencia";
        case BandTarget::level:             return "Nivel";
    }
    return {};
}

juce::String targetName (const Settings& settings, const Target& target)
{
    switch (target.kind)
    {
        case TargetKind::band:
            return fieldName ((BandTarget) target.field) + text (" \xc2\xb7 banda ") + juce::String (target.band + 1);
        case TargetKind::crossover:
            return "Crossover " + juce::String (target.index + 1);
        case TargetKind::slot:
        {
            const auto& slot = settings.slots[(size_t) juce::jlimit (0, maxSlots - 1, target.index)];
            return "Cantidad de " + modview::sourceName (slot.source);
        }
        case TargetKind::none:
        default:
            return {};
    }
}

std::vector<int> slotsReaching (const Settings& settings, const Target& target)
{
    std::vector<int> slots;
    for (int k = 0; k < maxSlots; ++k)
        if (settings.slots[(size_t) k].exists && settings.slots[(size_t) k].target == target)
            slots.push_back (k);
    return slots;
}

Knob::Modulation knobModulation (const Settings& settings, const Monitor& monitor, const Target& target, const Theme& theme)
{
    Knob::Modulation m;
    auto hasFollower = false, hasGenerator = false, ringChosen = false;
    for (const auto k : slotsReaching (settings, target))
    {
        const auto& slot = settings.slots[(size_t) k];
        m.connected = true;
        (isFollower (slot.source) ? hasFollower : hasGenerator) = true;
        if (! ringChosen && slot.enabled)
        {
            m.ring = theme.modulationColour (slot.source);
            ringChosen = true;
        }
    }
    if (hasFollower)
        m.dots[(size_t) m.numDots++] = theme.colours.modFollower;
    if (hasGenerator)
        m.dots[(size_t) m.numDots++] = theme.colours.modGenerator;
    if (ringChosen)
        if (const auto d = target.destination(); d >= 0)
            m.now = monitor.destinations[(size_t) d].load (std::memory_order_relaxed);
    return m;
}

Range modulationRange (const Settings& settings, const Target& target, float knob)
{
    auto low = knob, high = knob;
    for (const auto k : slotsReaching (settings, target))
    {
        const auto& slot = settings.slots[(size_t) k];
        if (! slot.enabled)
            continue;
        // A generator in the neutral sustain range also sends negative values.
        const auto reach = slot.amount;
        const auto twoSided = isGenerator (slot.source) && settings.generators[(size_t) (slot.source - maxFollowers)].neutralSustain;
        if (slot.inverted || twoSided)
            low -= reach;
        if (! slot.inverted || twoSided)
            high += reach;
    }
    return { juce::jlimit (0.0f, 1.0f, low), juce::jlimit (0.0f, 1.0f, high) };
}

std::unique_ptr<juce::Drawable> dotImage (juce::Colour colour)
{
    auto dot = std::make_unique<juce::DrawablePath>();
    juce::Path p;
    p.addEllipse (0.0f, 0.0f, 7.0f, 7.0f);
    dot->setPath (p);
    dot->setFill (colour);
    return dot;
}

juce::PopupMenu buildMenu (const Settings& settings, const Target& target, const juce::String& name, const Theme& theme)
{
    juce::PopupMenu menu;
    menu.addSectionHeader ("MODULAR " + name.toUpperCase() + " CON");

    auto followers = 0, generators = 0;
    for (int s = 0; s < maxSources; ++s)
    {
        if (! settings.sourceExists (s))
            continue;
        (isFollower (s) ? followers : generators)++;
        juce::PopupMenu::Item item (modview::sourceName (s));
        item.itemID = menuSourceBase + s;
        item.isTicked = settings.findSlot (s, target) >= 0;
        item.image = dotImage (theme.modulationColour (s));
        menu.addItem (std::move (item));
    }
    if (followers + generators > 0)
        menu.addSeparator();
    menu.addItem (menuNewFollower, "Nuevo seguidor", followers < maxFollowers);
    menu.addItem (menuNewGenerator, "Nuevo generador", generators < maxGenerators);

    if (const auto count = (int) slotsReaching (settings, target).size(); count > 0)
    {
        menu.addSeparator();
        menu.addItem (menuRemoveAll, "Quitar modulaciones (" + juce::String (count) + ")");
    }
    return menu;
}

int applyMenuResult (SatModulationStore& store, const Target& target, int result)
{
    auto added = -1;
    if (result >= menuSourceBase && result < menuSourceBase + maxSources)
    {
        const auto source = result - menuSourceBase;
        store.edit ([&] (Settings& m)
        {
            if (const auto slot = m.findSlot (source, target); slot >= 0)
                m.removeSlot (slot);
            else
                m.connect (source, target);
        });
    }
    else if (result == menuNewFollower || result == menuNewGenerator)
    {
        store.edit ([&] (Settings& m)
        {
            added = m.addSource (result == menuNewGenerator);
            if (added >= 0)
                m.connect (added, target);
        });
    }
    else if (result == menuRemoveAll)
    {
        store.edit ([&] (Settings& m) { m.disconnect (target); });
    }
    return added;
}

} // namespace pm::ui::modtarget
