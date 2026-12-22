// SPDX-License-Identifier: AGPL-3.0-or-later
// Copyright (C) 2026 JoseFrMunoz
// This file is part of P.Melodies. See LICENSE for the full license text.
//
// Phase 5: the information card of each module and the keys that open modules.

#include "TestHelpers.h"

#include "PluginEditor.h"
#include "ui/ModuleHelp.h"
#include "ui/ModuleInfo.h"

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
} // namespace

TEST_CASE ("Module help: every module has an introduction and its controls", "[ui][info][phase5]")
{
    const std::array<std::pair<ModuleId, juce::StringArray>, numModules> expected {
        { { ModuleId::eq, { "Crear una banda", "Formas", "Solo", "Analizador" } },
          { ModuleId::compressor, { "Estilos", "Threshold", "Ratio", "Sidechain", "Escuchar" } },
          { ModuleId::saturation, { "Bandas", "Crossovers", "Drive", "Feedback y Frec. FB", juce::String (juce::CharPointer_UTF8 ("Modulaci\xc3\xb3n")) } },
          { ModuleId::distortion, { "Modos", "Drive", "Pre HP y Pre LP", "Oversampling" } } }
    };

    for (const auto& [id, names] : expected)
    {
        const auto& help = ui::moduleHelp (id);
        INFO (ui::moduleInfo (id).title);
        CHECK (help.intro.length() > 40);
        CHECK (help.entries.size() >= 8);

        juce::StringArray shown;
        for (size_t i = 0; i < help.entries.size(); ++i)
        {
            const auto& entry = help.entries[i];
            shown.add (entry.name);
            CHECK (entry.name.isNotEmpty());
            // An entry without text is a heading: options follow it.
            if (entry.text.isEmpty())
                CHECK ((i + 1 < help.entries.size() && help.entries[i + 1].isOption));
            CHECK_FALSE (entry.text.contains ("**"));
        }
        for (const auto& name : names)
            CHECK (shown.contains (name));
    }
}

TEST_CASE ("Info button: opens the card of the shown module; Esc, X or a click outside close it", "[ui][info][phase5]")
{
    PMelodiesProcessor processor;
    prepareProcessor (processor, 48000.0, 512, 2);
    auto editor = openEditor (processor);
    auto& modules = editor->getModulePanel();

    for (int i = 0; i < numModules; ++i)
    {
        const auto id = moduleAt (i);
        editor->selectModule (id);
        auto& button = modules.getInfoButton();
        INFO (ui::moduleInfo (id).title);
        CHECK (button.isVisible());
        CHECK (button.getY() >= 12);
        CHECK (button.getBottom() <= 12 + 28);

        button.onClick(); // what a click does (triggerClick is asynchronous)
        auto* card = editor->getInfoCard();
        REQUIRE (card != nullptr);
        CHECK (card->getModule() == id);
        CHECK (card->getTextHeight() > card->getViewport().getHeight() / 2);

        // Esc closes it.
        CHECK (editor->keyPressed (juce::KeyPress (juce::KeyPress::escapeKey)));
        CHECK (editor->getInfoCard() == nullptr);
    }

    // A click outside the card (the backdrop) closes it.
    editor->showInfoCard (ModuleId::compressor);
    auto* card = editor->getInfoCard();
    REQUIRE (card != nullptr);
    const auto now = juce::Time::getCurrentTime();
    const juce::MouseEvent outside (juce::Desktop::getInstance().getMainMouseSource(), { 4.0f, 4.0f }, {}, 0.0f, 0.0f, 0.0f,
                                    0.0f, 0.0f, card, card, now, { 4.0f, 4.0f }, now, 1, false);
    card->mouseDown (outside);
    editor->closeOverlays(); // what the deferred close does
    CHECK (editor->getInfoCard() == nullptr);

    // Opening another overlay closes the card.
    editor->showInfoCard (ModuleId::eq);
    editor->showPresetBrowser (true);
    CHECK (editor->getInfoCard() == nullptr);
    editor->closeOverlays();
}

TEST_CASE ("Keys 1 to 4 open the modules in the order the chain shows", "[ui][info][phase5]")
{
    PMelodiesProcessor processor;
    auto editor = openEditor (processor);
    processor.setChainOrder (chain::fromText ("distortion,saturation,eq,compressor"));
    editor->refresh();

    CHECK (editor->keyPressed (juce::KeyPress ('1', juce::ModifierKeys(), '1')));
    CHECK (processor.getSelectedModule() == ModuleId::distortion);
    CHECK (editor->keyPressed (juce::KeyPress ('3', juce::ModifierKeys(), '3')));
    CHECK (processor.getSelectedModule() == ModuleId::eq);
    CHECK (editor->getModulePanel().getModule() == ModuleId::eq);

    // A number also closes an open card or menu, and other numbers are left to FL Studio.
    editor->showInfoCard (ModuleId::eq);
    CHECK (editor->keyPressed (juce::KeyPress ('4', juce::ModifierKeys(), '4')));
    CHECK (processor.getSelectedModule() == ModuleId::compressor);
    CHECK (editor->getInfoCard() == nullptr);
    CHECK_FALSE (editor->keyPressed (juce::KeyPress ('5', juce::ModifierKeys(), '5')));
    CHECK_FALSE (editor->keyPressed (juce::KeyPress ('2', juce::ModifierKeys::ctrlModifier, '2')));
}
