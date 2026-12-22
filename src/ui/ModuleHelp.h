// SPDX-License-Identifier: AGPL-3.0-or-later
// Copyright (C) 2026 JoseFrMunoz
// This file is part of P.Melodies. See LICENSE for the full license text.

#pragma once

#include "core/Module.h"

#include <juce_core/juce_core.h>

#include <array>
#include <vector>

namespace pm::ui
{

/** The text of a module's information card (P.P.'s phase 5 answer 8), from docs/dsp. */
struct ModuleHelp
{
    struct Entry
    {
        bool isOption = false; // an option of the entry above (a style, a mode…)
        juce::String name;
        juce::String text;
    };

    juce::String intro;
    std::vector<Entry> entries;
};

const ModuleHelp& moduleHelp (ModuleId id);

} // namespace pm::ui
