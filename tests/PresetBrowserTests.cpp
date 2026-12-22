// SPDX-License-Identifier: AGPL-3.0-or-later
// Copyright (C) 2026 JoseFrMunoz
// This file is part of P.Melodies. See LICENSE for the full license text.
//
// Phase 5: the preset browser and the preset controls of the header.

#include "TestHelpers.h"

#include "PluginEditor.h"
#include "core/Parameters.h"
#include "presets/FactoryPresets.h"
#include "ui/Preferences.h"

#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>

using namespace pm;
using namespace pmtest;

namespace
{
struct EditorCloser
{
    void operator() (PMelodiesEditor* editor) const
    {
        editor->getAudioProcessor()->editorBeingDeleted (editor);
        delete editor;
    }
};
using EditorPtr = std::unique_ptr<PMelodiesEditor, EditorCloser>;

EditorPtr openEditor (PMelodiesProcessor& processor)
{
    return EditorPtr (dynamic_cast<PMelodiesEditor*> (processor.createEditorAndMakeActive()));
}

/** The tests share one scratch user folder (tests/main.cpp): leave it empty, and no favourites. */
struct CleanPresetsAfterTest
{
    explicit CleanPresetsAfterTest (PMelodiesProcessor& p) : processor (p) {}
    ~CleanPresetsAfterTest()
    {
        for (const auto& file : processor.getPresets().getLibrary().getUserFolder().findChildFiles (juce::File::findFiles, false))
            file.deleteFile();
        processor.getPresets().getLibrary().rescan();
        ui::Preferences::get().setFavourites ({});
    }
    PMelodiesProcessor& processor;
};

float valueOf (PMelodiesProcessor& p, const char* id)
{
    auto& parameter = *p.getState().getParameter (id);
    return parameter.convertFrom0to1 (parameter.getValue());
}

const juce::String voice = "Voz";
} // namespace

TEST_CASE ("Every factory preset loads as itself (no asterisk right after loading)", "[preset][phase5]")
{
    PMelodiesProcessor p;
    auto& presets = p.getPresets();
    for (const auto& preset : presets.getLibrary().getPresets())
    {
        if (! preset.factory)
            continue;
        INFO (preset.name);
        REQUIRE (presets.load (preset));
        CHECK_FALSE (presets.isModified());
    }
}

TEST_CASE ("Header: preset name with category and asterisk; arrows step the list", "[ui][preset][phase5]")
{
    PMelodiesProcessor processor;
    CleanPresetsAfterTest clean (processor);
    prepareProcessor (processor, 48000.0, 512, 2);
    auto editor = openEditor (processor);
    auto& header = editor->getHeader();

    editor->refresh();
    CHECK (header.getShownPreset() == "Por defecto");

    processor.getPresets().filterCategory = voice;
    header.onPresetStep (1);
    CHECK (header.getShownPreset() == "Voz clara");
    header.onPresetStep (-1);
    CHECK (header.getShownPreset() == "Voz lo-fi"); // wraps to the last one of the category

    // Changing the sound shows the asterisk; undoing the change removes it.
    auto& output = *processor.getState().getParameter (param::id::outputGain);
    output.beginChangeGesture();
    output.setValueNotifyingHost (output.convertTo0to1 (-3.0f));
    output.endChangeGesture();
    processor.getHistory().flush();
    for (int i = 0; i < 6; ++i)
        editor->refresh();
    CHECK (header.getShownPreset() == "Voz lo-fi *");
    processor.getHistory().undo();
    for (int i = 0; i < 6; ++i)
        editor->refresh();
    CHECK (header.getShownPreset() == "Voz lo-fi");
    processor.getPresets().filterCategory = presets::Manager::allFilter();
}

TEST_CASE ("Preset browser: filter, search, favourite, double click loads", "[ui][preset][phase5]")
{
    PMelodiesProcessor processor;
    CleanPresetsAfterTest clean (processor);
    prepareProcessor (processor, 48000.0, 512, 2);
    auto editor = openEditor (processor);

    editor->showPresetBrowser (true);
    auto* browser = editor->getPresetBrowser();
    REQUIRE (browser != nullptr);
    CHECK (browser->getBounds() == editor->getRoot().getLocalBounds().withTrimmedTop (browser->getY()));

    CHECK (browser->getCount (presets::Manager::allFilter()) == 17);
    CHECK (browser->getCount ("808") == 4);
    CHECK (browser->getCount (presets::Manager::favouritesFilter()) == 0);

    browser->selectCategory ("808");
    CHECK (browser->getVisibleNames() == juce::StringArray { "808 con cuerpo", "808 limpio", "808 distorsionado", "808 agresivo" });
    browser->setSearchText ("limp");
    CHECK (browser->getVisibleNames() == juce::StringArray { "808 limpio" });
    CHECK (browser->getCount (presets::Manager::allFilter()) == 1); // counts follow the search

    browser->toggleFavourite (0);
    CHECK (browser->getCount (presets::Manager::favouritesFilter()) == 1);

    browser->loadRow (0);
    CHECK (processor.getPresets().getCurrentName() == "808 limpio");
    CHECK (editor->getHeader().getShownPreset() == "808 limpio");
    CHECK (valueOf (processor, param::id::saturationEnabled) == Catch::Approx (0.0f));

    // Esc closes it.
    CHECK (editor->keyPressed (juce::KeyPress (juce::KeyPress::escapeKey)));
    CHECK_FALSE (editor->isShowingPresetBrowser());

    // Settings and presets never overlap.
    editor->showPresetBrowser (true);
    editor->showSettings (true);
    CHECK_FALSE (editor->isShowingPresetBrowser());
    editor->showPresetBrowser (true);
    CHECK_FALSE (editor->isShowingSettings());
    processor.getPresets().filterCategory = presets::Manager::allFilter();
    processor.getPresets().searchText = {};
}

TEST_CASE ("Guardar como: name and category, asks before overwriting", "[ui][preset][phase5]")
{
    PMelodiesProcessor processor;
    CleanPresetsAfterTest clean (processor);
    prepareProcessor (processor, 48000.0, 512, 2);
    auto editor = openEditor (processor);

    // The header's save button opens the browser with the card, named after the current preset.
    editor->getHeader().onSavePreset();
    auto* browser = editor->getPresetBrowser();
    REQUIRE (browser != nullptr);
    CHECK (browser->isSaveDialogOpen());

    CHECK (browser->submitSave ("Mi 808", "808").isEmpty());
    CHECK (processor.getPresets().getCurrentName() == "Mi 808");
    CHECK (browser->getCount (presets::category::mine()) == 1);
    CHECK (browser->getCount ("808") == 5);

    // The same name again: the card asks, and only "Sobrescribir" writes.
    browser->openSaveDialog();
    const auto question = browser->submitSave ("Mi 808", voice);
    CHECK (question.contains ("Sobrescribir"));
    CHECK (processor.getPresets().getLibrary().find ("user/808/Mi 808") != nullptr);
    browser->confirmOverwrite();
    CHECK (processor.getPresets().getLibrary().find ("user/Voz/Mi 808") != nullptr);
    CHECK (processor.getPresets().getLibrary().find ("user/808/Mi 808") == nullptr);
    CHECK (browser->getCount (presets::category::mine()) == 1);

    browser->openSaveDialog();
    CHECK (browser->submitSave ("  ", voice).isNotEmpty());
    browser->cancelSave();
}

TEST_CASE ("No keyboard shortcut saves a preset", "[ui][preset][phase5]")
{
    PMelodiesProcessor processor;
    CleanPresetsAfterTest clean (processor);
    auto editor = openEditor (processor);
    for (const int modifiers : { (int) juce::ModifierKeys::commandModifier, (int) juce::ModifierKeys::ctrlModifier,
                                 juce::ModifierKeys::commandModifier | juce::ModifierKeys::shiftModifier })
        editor->keyPressed (juce::KeyPress ('s', juce::ModifierKeys (modifiers), 0));
    CHECK (processor.getPresets().getLibrary().getUserFolder().getNumberOfChildFiles (juce::File::findFiles) == 0);
    CHECK_FALSE (editor->isShowingPresetBrowser());
}
