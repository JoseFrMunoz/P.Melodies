// SPDX-License-Identifier: AGPL-3.0-or-later
// Copyright (C) 2026 JoseFrMunoz
// This file is part of P.Melodies. See LICENSE for the full license text.
//
// Phase 5: the "Ajustes" panel and the user preferences it shows (window size, theme, tooltips).

#include "TestHelpers.h"

#include "PluginEditor.h"
#include "ui/Preferences.h"
#include "core/Parameters.h"
#include "ui/components/Knob.h"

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

juce::MouseEvent mouseEvent (juce::Component& c, juce::Point<float> position)
{
    const auto now = juce::Time::getCurrentTime();
    return { juce::Desktop::getInstance().getMainMouseSource(), position, {}, juce::MouseInputSource::defaultPressure,
             0.0f, 0.0f, 0.0f, 0.0f, &c, &c, now, position, now, 1, false };
}

/** Puts the preferences back to their defaults when a test ends. */
struct DefaultPreferencesAfterTest
{
    ~DefaultPreferencesAfterTest()
    {
        auto& p = ui::Preferences::get();
        p.setThemeKey ("dark");
        p.setWindowScalePercent (100);
        p.setTooltipsEnabled (true);
    }
};
} // namespace

TEST_CASE ("Window size: 75 to 150 % of 1000 x 512, the same in every window", "[ui][settings][phase5]")
{
    DefaultPreferencesAfterTest restore;
    PMelodiesProcessor first, second;
    prepareProcessor (first, 48000.0, 512, 2);
    prepareProcessor (second, 48000.0, 512, 2);
    auto editorA = openEditor (first);
    auto editorB = openEditor (second);

    editorA->showSettings (true);
    auto& selector = editorA->getSettings()->getWindowSizeSelector();
    CHECK (selector.getNumOptions() == 4);
    CHECK (selector.getSelectedIndex() == 1); // 100 %

    const std::pair<int, juce::Point<int>> sizes[] { { 0, { 750, 384 } }, { 2, { 1250, 640 } }, { 3, { 1500, 768 } }, { 1, { 1000, 512 } } };
    for (const auto& [index, size] : sizes)
    {
        selector.setSelectedIndex (index);
        for (auto* editor : { editorA.get(), editorB.get() })
        {
            CHECK (editor->getWidth() == size.x);
            CHECK (editor->getHeight() == size.y);
            // The interface keeps its layout and is scaled as a whole.
            CHECK (editor->getRoot().getWidth() == 1000);
            CHECK (editor->getRoot().getBoundsInParent().getRight() == size.x);
            CHECK (editor->getRoot().getBoundsInParent().getBottom() == size.y);
        }
    }

    // Remembered for new windows; not part of the project.
    selector.setSelectedIndex (2);
    editorB.reset();
    editorB = openEditor (second);
    CHECK (editorB->getWidth() == 1250);
    juce::MemoryBlock project;
    second.getStateInformation (project);
    CHECK_FALSE (project.toString().contains ("windowScale"));

    // A value that is not one of the four sizes is ignored.
    ui::Preferences::get().setWindowScalePercent (90);
    CHECK (ui::Preferences::get().getWindowScalePercent() == 125);
}

TEST_CASE ("Scaled window: a knob value bubble scales with the interface", "[ui][settings][phase5]")
{
    DefaultPreferencesAfterTest restore;
    ui::Preferences::get().setWindowScalePercent (150);
    PMelodiesProcessor processor;
    prepareProcessor (processor, 48000.0, 512, 2);
    auto editor = openEditor (processor);
    REQUIRE (editor->getWidth() == 1500);

    // The bubble is a child of the scaled root, so it is drawn at 150 % like the knob.
    auto* knob = editor->getModulePanel().getCompPanel().findKnob (param::id::compThreshold);
    REQUIRE (knob != nullptr);
    const auto before = editor->getRoot().getNumChildComponents();
    const auto centre = knob->getLocalBounds().getCentre().toFloat();
    knob->mouseDown (mouseEvent (*knob, centre));
    CHECK (editor->getRoot().getNumChildComponents() == before + 1);
    CHECK (editor->getNumChildComponents() == 1); // only the root
    knob->mouseUp (mouseEvent (*knob, centre));
    CHECK (editor->getRoot().getNumChildComponents() == before);
}

TEST_CASE ("Ajustes: theme cards and the tooltips switch change the user preferences", "[ui][settings][phase5]")
{
    DefaultPreferencesAfterTest restore;
    PMelodiesProcessor processor;
    prepareProcessor (processor, 48000.0, 512, 2);
    auto editor = openEditor (processor);
    CHECK (editor->areTooltipsShown());

    editor->showSettings (true);
    auto& settings = *editor->getSettings();

    settings.getThemeCard (ui::ThemeId::light).onClick();
    CHECK (editor->getTheme().id == ui::ThemeId::light);
    CHECK (ui::Preferences::get().getThemeKey() == "light");

    // Tooltips off: no tooltip window at all; on again: it is back.
    auto& tooltips = settings.getTooltipsSwitch();
    CHECK (tooltips.getToggleState());
    tooltips.setToggleState (false, juce::sendNotificationSync);
    CHECK_FALSE (ui::Preferences::get().areTooltipsEnabled());
    CHECK_FALSE (editor->areTooltipsShown());
    tooltips.setToggleState (true, juce::sendNotificationSync);
    CHECK (editor->areTooltipsShown());

    // The panel follows a change made elsewhere (e.g. the theme menu or another window).
    ui::Preferences::get().setTooltipsEnabled (false);
    CHECK_FALSE (tooltips.getToggleState());
    ui::Preferences::get().setWindowScalePercent (75);
    CHECK (settings.getWindowSizeSelector().getSelectedIndex() == 0);

    // The preferences file holds all three.
    const auto xml = ui::Preferences::get().getFile().loadFileAsString();
    CHECK (xml.contains ("light"));
    CHECK (xml.contains ("windowScale"));
    CHECK (xml.contains ("tooltips"));
}
