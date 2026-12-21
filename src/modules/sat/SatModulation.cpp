// SPDX-License-Identifier: AGPL-3.0-or-later
// Copyright (C) 2026 JoseFrMunoz
// This file is part of P.Melodies. See LICENSE for the full license text.

#include "modules/sat/SatModulation.h"

#include <algorithm>
#include <cmath>

namespace pm::sat::mod
{

namespace
{
float clampFinite (float value, float low, float high, float fallback) noexcept
{
    return std::isfinite (value) ? std::clamp (value, low, high) : fallback;
}

bool isValidTarget (const Target& t) noexcept
{
    switch (t.kind)
    {
        case TargetKind::band:      return t.band >= 0 && t.band < maxBands && t.field >= 0 && t.field < numBandTargets;
        case TargetKind::crossover: return t.index >= 0 && t.index < maxCrossovers;
        case TargetKind::slot:      return t.index >= 0 && t.index < maxSlots;
        case TargetKind::none:      break;
    }
    return false;
}
} // namespace

int Target::destination() const noexcept
{
    if (! isValidTarget (*this))
        return -1;
    switch (kind)
    {
        case TargetKind::band:      return bandDestination (band, (BandTarget) field);
        case TargetKind::crossover: return crossoverDestination (index);
        case TargetKind::slot:      return slotDestination (index);
        case TargetKind::none:      break;
    }
    return -1;
}

bool Settings::sourceExists (int source) const noexcept
{
    if (isFollower (source))
        return followers[(size_t) source].exists;
    if (isGenerator (source))
        return generators[(size_t) (source - maxFollowers)].exists;
    return false;
}

int Settings::input (int source) const noexcept
{
    if (isFollower (source))
        return followers[(size_t) source].input;
    if (isGenerator (source))
        return generators[(size_t) (source - maxFollowers)].input;
    return inputMain;
}

bool Settings::hasSources() const noexcept
{
    for (int s = 0; s < maxSources; ++s)
        if (sourceExists (s))
            return true;
    return false;
}

bool Settings::isSlotActive (int slot) const noexcept
{
    if (slot < 0 || slot >= maxSlots)
        return false;
    const auto& s = slots[(size_t) slot];
    return s.exists && s.enabled;
}

bool Settings::hasActiveSlots() const noexcept
{
    for (int k = 0; k < maxSlots; ++k)
        if (isSlotActive (k))
            return true;
    return false;
}

bool Settings::isBandModulated (int band) const noexcept
{
    for (int k = 0; k < maxSlots; ++k)
        if (isSlotActive (k) && slots[(size_t) k].target.kind == TargetKind::band && slots[(size_t) k].target.band == band)
            return true;
    return false;
}

bool Settings::isTargetModulated (const Target& target) const noexcept
{
    for (int k = 0; k < maxSlots; ++k)
        if (isSlotActive (k) && slots[(size_t) k].target == target)
            return true;
    return false;
}

int Settings::findSlot (int source, const Target& target) const noexcept
{
    for (int k = 0; k < maxSlots; ++k)
    {
        const auto& s = slots[(size_t) k];
        if (s.exists && s.source == source && s.target == target)
            return k;
    }
    return -1;
}

int Settings::addSource (bool generator) noexcept
{
    if (generator)
    {
        for (int g = 0; g < maxGenerators; ++g)
            if (! generators[(size_t) g].exists)
            {
                generators[(size_t) g] = {};
                generators[(size_t) g].exists = true;
                return generatorSource (g);
            }
        return -1;
    }

    for (int f = 0; f < maxFollowers; ++f)
        if (! followers[(size_t) f].exists)
        {
            followers[(size_t) f] = {};
            followers[(size_t) f].exists = true;
            return followerSource (f);
        }
    return -1;
}

void Settings::removeSource (int source) noexcept
{
    if (isFollower (source))
        followers[(size_t) source] = {};
    else if (isGenerator (source))
        generators[(size_t) (source - maxFollowers)] = {};
    sanitise(); // drops its slots, then the slots that modulated them
}

int Settings::connect (int source, const Target& target) noexcept
{
    if (! sourceExists (source) || ! isValidTarget (target))
        return -1;

    if (target.kind == TargetKind::slot)
    {
        // One level only: the slot must exist, must not modulate a slot itself, and a source
        // does not modulate its own connection.
        const auto& modulated = slots[(size_t) target.index];
        if (! modulated.exists || modulated.target.kind == TargetKind::slot || modulated.source == source)
            return -1;
    }

    if (const auto existing = findSlot (source, target); existing >= 0)
        return existing;

    for (int k = 0; k < maxSlots; ++k)
        if (! slots[(size_t) k].exists)
        {
            slots[(size_t) k] = {};
            slots[(size_t) k].exists = true;
            slots[(size_t) k].source = source;
            slots[(size_t) k].target = target;
            return k;
        }
    return -1;
}

void Settings::removeSlot (int slot) noexcept
{
    if (slot < 0 || slot >= maxSlots)
        return;
    slots[(size_t) slot] = {};
    sanitise();
}

void Settings::disconnect (const Target& target) noexcept
{
    for (auto& s : slots)
        if (s.exists && s.target == target)
            s = {};
    sanitise();
}

void Settings::bandInserted (int band) noexcept
{
    if (band < 0 || band >= maxBands - 1)
        return;

    // Inputs: bands above the split move up.
    const auto moveInput = [band] (int& input)
    {
        if (input >= inputBand0 && input - inputBand0 > band)
            input = std::min (input + 1, numInputs - 1);
    };
    for (auto& f : followers)
        moveInput (f.input);
    for (auto& g : generators)
        moveInput (g.input);

    // Targets: bands above the split and crossovers from the split up move up one place.
    std::array<bool, maxSlots> copyToNew {};
    for (int k = 0; k < maxSlots; ++k)
    {
        auto& s = slots[(size_t) k];
        if (! s.exists)
            continue;
        if (s.target.kind == TargetKind::band)
        {
            if (s.target.band > band)
                ++s.target.band;
            else if (s.target.band == band)
                copyToNew[(size_t) k] = true;
        }
        else if (s.target.kind == TargetKind::crossover && s.target.index >= band)
        {
            ++s.target.index;
        }
    }

    // The new band copies the slots of the band it came from.
    for (int k = 0; k < maxSlots; ++k)
    {
        if (! copyToNew[(size_t) k])
            continue;
        const auto original = slots[(size_t) k];
        auto target = original.target;
        target.band = band + 1;
        if (const auto copy = connect (original.source, target); copy >= 0)
        {
            slots[(size_t) copy].amount = original.amount;
            slots[(size_t) copy].inverted = original.inverted;
            slots[(size_t) copy].enabled = original.enabled;
        }
    }

    sanitise();
}

void Settings::bandRemoved (int band) noexcept
{
    if (band < 0 || band >= maxBands)
        return;

    // The first band gives its place to the second; any other band to the one below it.
    const auto heir = band == 0 ? 0 : band - 1;
    const auto moveInput = [band, heir] (int& input)
    {
        if (input < inputBand0)
            return;
        const auto b = input - inputBand0;
        if (b == band)
            input = bandInput (heir);
        else if (b > band)
            input = bandInput (b - 1);
    };
    for (auto& f : followers)
        moveInput (f.input);
    for (auto& g : generators)
        moveInput (g.input);

    const auto removedCrossover = band == 0 ? 0 : band - 1;
    for (auto& s : slots)
    {
        if (! s.exists)
            continue;
        if (s.target.kind == TargetKind::band)
        {
            if (s.target.band == band)
                s = {};
            else if (s.target.band > band)
                --s.target.band;
        }
        else if (s.target.kind == TargetKind::crossover)
        {
            if (s.target.index == removedCrossover)
                s = {};
            else if (s.target.index > removedCrossover)
                --s.target.index;
        }
    }

    sanitise();
}

void Settings::sanitise() noexcept
{
    for (auto& f : followers)
    {
        if (! f.exists)
        {
            f = {};
            continue;
        }
        f.input = std::clamp (f.input, 0, numInputs - 1);
        f.attackMs = clampFinite (f.attackMs, minFollowerAttackMs, maxFollowerAttackMs, Follower {}.attackMs);
        f.releaseMs = clampFinite (f.releaseMs, minFollowerReleaseMs, maxFollowerReleaseMs, Follower {}.releaseMs);
    }

    for (auto& g : generators)
    {
        if (! g.exists)
        {
            g = {};
            continue;
        }
        const Generator defaults;
        g.input = std::clamp (g.input, 0, numInputs - 1);
        g.thresholdDb = clampFinite (g.thresholdDb, minThresholdDb, maxThresholdDb, defaults.thresholdDb);
        g.delayMs = clampFinite (g.delayMs, 0.0f, maxStageMs, defaults.delayMs);
        g.attackMs = clampFinite (g.attackMs, minStageMs, maxStageMs, defaults.attackMs);
        g.decayMs = clampFinite (g.decayMs, minStageMs, maxStageMs, defaults.decayMs);
        g.sustain = clampFinite (g.sustain, 0.0f, 1.0f, defaults.sustain);
        g.holdMs = clampFinite (g.holdMs, 0.0f, maxStageMs, defaults.holdMs);
        g.releaseMs = clampFinite (g.releaseMs, minStageMs, maxGeneratorReleaseMs, defaults.releaseMs);
        g.attackSlope = clampFinite (g.attackSlope, -1.0f, 1.0f, 0.0f);
        g.decaySlope = clampFinite (g.decaySlope, -1.0f, 1.0f, 0.0f);
        g.releaseSlope = clampFinite (g.releaseSlope, -1.0f, 1.0f, 0.0f);
    }

    // Slots: a source that exists, a valid destination, no duplicates.
    for (int k = 0; k < maxSlots; ++k)
    {
        auto& s = slots[(size_t) k];
        if (! s.exists)
        {
            s = {};
            continue;
        }
        s.amount = clampFinite (s.amount, 0.0f, 1.0f, Slot {}.amount);
        auto valid = sourceExists (s.source) && isValidTarget (s.target);
        if (valid && s.target.kind == TargetKind::slot && s.target.index == k)
            valid = false;
        for (int other = 0; valid && other < k; ++other)
            if (slots[(size_t) other].exists && slots[(size_t) other].source == s.source && slots[(size_t) other].target == s.target)
                valid = false;
        if (! valid)
            s = {};
    }

    // Slot modulation: one level, onto a slot that exists and is fed by another source.
    // Repeated until stable, since removing a slot removes the slots that modulated it.
    for (auto changed = true; changed;)
    {
        changed = false;
        for (auto& s : slots)
        {
            if (! s.exists || s.target.kind != TargetKind::slot)
                continue;
            const auto& modulated = slots[(size_t) s.target.index];
            if (! modulated.exists || modulated.target.kind == TargetKind::slot || modulated.source == s.source)
            {
                s = {};
                changed = true;
            }
        }
    }
}

const char* sourceName (int source) noexcept
{
    static constexpr std::array<const char*, maxSources> names {
        "Seguidor 1", "Seguidor 2", "Seguidor 3", "Seguidor 4", "Generador 1", "Generador 2", "Generador 3", "Generador 4"
    };
    return source >= 0 && source < maxSources ? names[(size_t) source] : "";
}

} // namespace pm::sat::mod
