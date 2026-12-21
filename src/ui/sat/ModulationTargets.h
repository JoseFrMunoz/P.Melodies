// SPDX-License-Identifier: AGPL-3.0-or-later
// Copyright (C) 2026 JoseFrMunoz
// This file is part of P.Melodies. See LICENSE for the full license text.

#pragma once

#include "core/Parameters.h"
#include "modules/sat/SatModulation.h"
#include "modules/sat/SatModulationMonitor.h"
#include "ui/components/Knob.h"

#include <optional>
#include <vector>

namespace pm
{
class SatModulationStore;
}

namespace pm::ui
{
struct Theme;

/** What the saturation's interface needs to know about the destinations of the modulation (§12). */
namespace modtarget
{
/** The band knob a destination is, and back (style and bypass cannot be modulated). */
std::optional<sat::mod::BandTarget> bandTargetOf (param::SatField field) noexcept;
param::SatField fieldOf (sat::mod::BandTarget target) noexcept;

/** "Drive", "Frec. FB", "Presencia"… */
juce::String fieldName (sat::mod::BandTarget target);

/** "Drive · banda 2", "Crossover 1", "Cantidad de Seguidor 1". */
juce::String targetName (const sat::mod::Settings& settings, const sat::mod::Target& target);

/** Existing slots that reach a destination directly, in slot order. */
std::vector<int> slotsReaching (const sat::mod::Settings& settings, const sat::mod::Target& target);

/** Ring and dots of a modulated knob (Knob::Modulation): from the settings and what the engine does now. */
Knob::Modulation knobModulation (const sat::mod::Settings& settings, const sat::mod::Monitor& monitor,
                                 const sat::mod::Target& target, const Theme& theme);

/** How far the modulation can take a destination, from its knob (0–1 scales), with every source at full. */
struct Range
{
    float low, high;
};
Range modulationRange (const sat::mod::Settings& settings, const sat::mod::Target& target, float knob);

/**
    Right click on a knob or a crossover (design 08-06): MODULAR <NAME> CON, the sources (ticked if
    connected: choosing one connects or disconnects it), new follower or generator (added and
    connected), and "Quitar modulaciones (n)".
*/
juce::PopupMenu buildMenu (const sat::mod::Settings& settings, const sat::mod::Target& target, const juce::String& name,
                           const Theme& theme);

/** Applies a choice of that menu. Returns the source it added, or −1. */
int applyMenuResult (SatModulationStore& store, const sat::mod::Target& target, int result);

/** Menu ids (for the tests). */
inline constexpr int menuSourceBase = 1; // + source
inline constexpr int menuNewFollower = 100;
inline constexpr int menuNewGenerator = 101;
inline constexpr int menuRemoveAll = 200;

/** A small round dot, for menus. */
std::unique_ptr<juce::Drawable> dotImage (juce::Colour colour);
} // namespace modtarget

} // namespace pm::ui
