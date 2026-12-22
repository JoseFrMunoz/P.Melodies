// SPDX-License-Identifier: AGPL-3.0-or-later
// Copyright (C) 2026 JoseFrMunoz
// This file is part of P.Melodies. See LICENSE for the full license text.

#include <catch2/catch_session.hpp>
#include <juce_events/juce_events.h>

#include "PluginProcessor.h"
#include "ui/Preferences.h"

int main (int argc, char* argv[])
{
    // Some JUCE classes (timers, the message manager used by parameter attachments and the
    // editor) need JUCE to be initialised, exactly like inside a host.
    juce::ScopedJuceInitialiser_GUI juceInit;

    // The tests never read or write the real user preferences.
    const juce::TemporaryFile preferences (".xml");
    pm::ui::Preferences::useFileForTesting (preferences.getFile());

    // Nor the real preset folder: each run gets an empty scratch folder.
    const juce::TemporaryFile presetFolder;
    presetFolder.getFile().createDirectory();
    pm::PMelodiesProcessor::setUserPresetFolderForTesting (presetFolder.getFile());

    return Catch::Session().run (argc, argv);
}
