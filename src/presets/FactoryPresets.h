// SPDX-License-Identifier: AGPL-3.0-or-later
// Copyright (C) 2026 JoseFrMunoz
// This file is part of P.Melodies. See LICENSE for the full license text.

#pragma once

#include <juce_data_structures/juce_data_structures.h>

#include <vector>

namespace pm::presets
{

/**
    The factory presets (P.P.'s phase 5 answer 2): a neutral Init and four per category, with
    Spanish names. Each one lists only what differs from the defaults; the rest stays at its
    default value when it loads.
*/
struct FactoryPreset
{
    juce::String name;
    juce::String category;
    juce::ValueTree sound; // see core/SoundState.h
};

const std::vector<FactoryPreset>& factoryPresets();

} // namespace pm::presets
