// SPDX-License-Identifier: AGPL-3.0-or-later
// Copyright (C) 2026 JoseFrMunoz
// This file is part of P.Melodies. See LICENSE for the full license text.

#pragma once

#include <juce_audio_processors/juce_audio_processors.h>

namespace pm
{
class PMelodiesProcessor;
}

namespace pm::sound
{

/**
    A "sound": what a preset holds and what each A/B slot holds (spec §8.3, §12 phase 5 answers):
    every module parameter, the chain order, the saturation's modulation, input, output and global
    mix. Not part of it: the global quality, the safety clipper and its ceiling, the plugin bypass
    and the equal-loudness comparison (they belong to the project or are listening aids), nor
    interface state (selected page, EQ display…).

    Stored as a readable tree:
        <Sound chainOrder="eq,comp,sat,dist">
          <Param id="eqBand1Frequency" value="440"/> …          (real values, not 0–1)
          <SatModulation> … </SatModulation>
        </Sound>
*/
inline const juce::Identifier soundType ("Sound");
inline const juce::Identifier paramType ("Param");
inline const juce::Identifier idProperty ("id");
inline const juce::Identifier valueProperty ("value");
inline const juce::Identifier chainOrderProperty ("chainOrder");

/** False for the project-wide parameters (quality, clipper, ceiling, bypass, comparison). */
bool isSoundParameter (const juce::String& parameterId);

/** The current sound of the plugin (message thread). */
juce::ValueTree capture (PMelodiesProcessor& processor);

/**
    Makes `sound` the current sound (message thread). Parameters it does not mention go to their
    defaults, values out of range are clamped and unknown ids are ignored, so older or hand-edited
    files load safely. The project-wide parameters are left as they are.
*/
void apply (PMelodiesProcessor& processor, const juce::ValueTree& sound);

/** A copy of `sound` in the current format (older files: see param::migrateLegacyEqCharacter()). */
juce::ValueTree upgraded (const juce::ValueTree& sound);

/** True when both trees describe the same sound (ignores the order of the entries). */
bool isSameSound (const juce::ValueTree& a, const juce::ValueTree& b);

} // namespace pm::sound
