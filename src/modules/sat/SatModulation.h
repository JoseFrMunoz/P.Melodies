// SPDX-License-Identifier: AGPL-3.0-or-later
// Copyright (C) 2026 JoseFrMunoz
// This file is part of P.Melodies. See LICENSE for the full license text.

#pragma once

#include "dsp/sat/Crossover.h"

#include <array>
#include <cstdint>

namespace pm::sat::mod
{

/**
    Modulation of the saturation (phase 3, §12 «Saturación: modulación»): what the user set up.
    A plain struct with fixed arrays, so the audio thread can copy it every block without
    allocating (docs/dsp/saturacion.md, §13).

    - Sources: up to 4 envelope followers and 4 envelope generators. A source is identified by
      its index: 0–3 are the followers ("Seguidor 1–4"), 4–7 the generators ("Generador 1–4").
    - Slots (connections): up to 32. Each one takes a source to a destination with an amount
      (0–1), a sign and an on/off switch. Destinations are the 10 continuous knobs of a band, a
      crossover, or the amount of another slot (one level only: a slot that modulates a slot
      cannot itself be modulated).
    - Everything is in the knob's own 0–1 scale: value = clamp (knob + Σ sign · amount · source).
*/

inline constexpr int maxBands = dsp::sat::maxBands;
inline constexpr int maxCrossovers = dsp::sat::maxCrossovers;
inline constexpr int maxFollowers = 4;
inline constexpr int maxGenerators = 4;
inline constexpr int maxSources = maxFollowers + maxGenerators;
inline constexpr int maxSlots = 32;

inline constexpr bool isFollower (int source) noexcept { return source >= 0 && source < maxFollowers; }
inline constexpr bool isGenerator (int source) noexcept { return source >= maxFollowers && source < maxSources; }
inline constexpr int followerSource (int follower) noexcept { return follower; }
inline constexpr int generatorSource (int generator) noexcept { return maxFollowers + generator; }

/** What a source listens to: the plugin input, the sidechain, or one band (before its processing). */
inline constexpr int inputMain = 0;
inline constexpr int inputSidechain = 1;
inline constexpr int inputBand0 = 2;
inline constexpr int numInputs = inputBand0 + maxBands;
inline constexpr int bandInput (int band) noexcept { return inputBand0 + band; }

/** The continuous knobs of a band that can be modulated, in panel order. */
enum class BandTarget : int
{
    drive,
    mix,
    feedback,
    feedbackFrequency,
    dynamics,
    low,
    mid,
    high,
    presence,
    level
};

inline constexpr int numBandTargets = 10;

/** Destinations as one flat index (for the live values the interface shows). */
inline constexpr int numBandDestinations = maxBands * numBandTargets;
inline constexpr int numDestinations = numBandDestinations + maxCrossovers + maxSlots;
inline constexpr int bandDestination (int band, BandTarget field) noexcept { return band * numBandTargets + (int) field; }
inline constexpr int crossoverDestination (int crossover) noexcept { return numBandDestinations + crossover; }
inline constexpr int slotDestination (int slot) noexcept { return numBandDestinations + maxCrossovers + slot; }

// Ranges of the source settings (internal decision, docs/dsp/saturacion.md §13).
inline constexpr float minFollowerAttackMs = 0.1f, maxFollowerAttackMs = 500.0f;
inline constexpr float minFollowerReleaseMs = 1.0f, maxFollowerReleaseMs = 5000.0f;
inline constexpr float minThresholdDb = -60.0f, maxThresholdDb = 0.0f;
inline constexpr float maxStageMs = 5000.0f;      // delay, decay and hold
inline constexpr float minStageMs = 0.1f;         // attack (and the shortest decay or release)
inline constexpr float maxGeneratorReleaseMs = 10000.0f;

struct Follower
{
    bool exists = false;
    int input = inputMain;
    bool transient = false; // false: envelope mode
    float attackMs = 10.0f;
    float releaseMs = 150.0f;

    bool operator== (const Follower&) const = default;
};

struct Generator
{
    bool exists = false;
    int input = inputMain;
    bool neutralSustain = false; // false: 0 … 1; true: the sustain level is 0
    float thresholdDb = -24.0f;
    float delayMs = 0.0f;
    float attackMs = 8.0f;
    float decayMs = 120.0f;
    float sustain = 0.45f; // 0–1
    float holdMs = 50.0f;  // after the input falls below the threshold
    float releaseMs = 300.0f;
    float attackSlope = 0.0f; // −1 (fast start) … 0 (straight) … 1 (slow start)
    float decaySlope = 0.0f;
    float releaseSlope = 0.0f;

    bool operator== (const Generator&) const = default;
};

enum class TargetKind : int
{
    none,
    band,
    crossover,
    slot
};

struct Target
{
    TargetKind kind = TargetKind::none;
    int band = 0;  // band targets
    int field = 0; // band targets: a BandTarget
    int index = 0; // crossover or slot targets

    static Target forBand (int band, BandTarget field) noexcept { return { TargetKind::band, band, (int) field, 0 }; }
    static Target forCrossover (int crossover) noexcept { return { TargetKind::crossover, 0, 0, crossover }; }
    static Target forSlot (int slot) noexcept { return { TargetKind::slot, 0, 0, slot }; }

    /** Flat destination index (see numDestinations), or −1. */
    int destination() const noexcept;

    bool operator== (const Target&) const = default;
};

struct Slot
{
    bool exists = false;
    int source = 0;
    Target target;
    float amount = 0.5f; // 0–1 of the destination's knob range
    bool inverted = false;
    bool enabled = true;

    bool operator== (const Slot&) const = default;
};

struct Settings
{
    std::array<Follower, maxFollowers> followers {};
    std::array<Generator, maxGenerators> generators {};
    std::array<Slot, maxSlots> slots {};

    bool operator== (const Settings&) const = default;

    bool sourceExists (int source) const noexcept;
    int input (int source) const noexcept;
    bool hasSources() const noexcept;

    /** A slot that exists and is switched on. */
    bool isSlotActive (int slot) const noexcept;
    bool hasActiveSlots() const noexcept;

    /** True if some active slot reaches this band (its knobs) or this crossover. */
    bool isBandModulated (int band) const noexcept;
    bool isTargetModulated (const Target& target) const noexcept;

    /** Slot connecting this source to this destination, or −1. */
    int findSlot (int source, const Target& target) const noexcept;

    // Editing (message thread). Each one leaves the settings sanitised.

    /** Adds a follower or a generator at the first free place. Returns its source index, or −1 if full. */
    int addSource (bool generator) noexcept;

    /** Removes a source with every slot it feeds (and the slots that modulated those). */
    void removeSource (int source) noexcept;

    /**
        Connects a source to a destination: the existing slot if there is one, else a new one with
        the default amount. Returns the slot, or −1 when it cannot be made (no room, invalid).
    */
    int connect (int source, const Target& target) noexcept;

    /** Removes a slot and the slots that modulated it. */
    void removeSlot (int slot) noexcept;

    /** Removes every slot that reaches a destination (directly). */
    void disconnect (const Target& target) noexcept;

    /**
        The interface split band `band` in two (SatController): the new band is band + 1, bands
        above move up one place, and so do the crossovers from `band` up. The new band copies the
        slots of the one it came from (it copies its settings), room permitting.
    */
    void bandInserted (int band) noexcept;

    /**
        The interface removed `band`: its slots go, bands above move down, and the crossover that
        went (band − 1, or 0 for the first band) loses its slots. Sources that listened to the
        removed band now listen to the band that took its place.
    */
    void bandRemoved (int band) noexcept;

    /** Clamps every value, drops invalid or duplicated slots and nested slot modulation. */
    void sanitise() noexcept;
};

/** Display name, as in the approved mockup: "Seguidor 1" … "Generador 4". */
const char* sourceName (int source) noexcept;

} // namespace pm::sat::mod
