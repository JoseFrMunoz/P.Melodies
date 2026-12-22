// SPDX-License-Identifier: AGPL-3.0-or-later
// Copyright (C) 2026 JoseFrMunoz
// This file is part of P.Melodies. See LICENSE for the full license text.
//
// Phase 5: the four looks, the theme preference shared by every window and the theme menu.

#include "TestHelpers.h"

#include "PluginEditor.h"
#include "ui/Preferences.h"
#include "ui/layout/HeaderBar.h"
#include "ui/theme/Theme.h"

#include <catch2/catch_test_macros.hpp>

#include <set>

using namespace pm;
using namespace pmtest;

namespace
{
/** Closes the window as a host does: it tells the processor first. */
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

/** Restores the default look when a test ends, so tests do not depend on each other. */
struct DefaultThemeAfterTest
{
    ~DefaultThemeAfterTest() { ui::Preferences::get().setThemeKey ("dark"); }
};

void savePng (const juce::Image& image, const juce::String& name)
{
    const auto dir = juce::SystemStats::getEnvironmentVariable ("PM_SNAPSHOT_DIR", {});
    if (dir.isEmpty())
        return;
    juce::File file = juce::File (dir).getChildFile (name + ".png");
    file.deleteFile();
    juce::FileOutputStream out (file);
    juce::PNGImageFormat().writeImageToStream (image, out);
}
} // namespace

TEST_CASE ("Themes: four looks with their own names, keys and accents", "[ui][theme][phase5]")
{
    std::set<juce::String> keys, names;
    std::set<juce::uint32> accents;
    for (int i = 0; i < ui::numThemes; ++i)
    {
        const auto& theme = ui::Theme::get ((ui::ThemeId) i);
        CHECK (theme.id == (ui::ThemeId) i);
        CHECK (&ui::Theme::fromKey (theme.key) == &theme);
        keys.insert (theme.key);
        names.insert (theme.name);
        accents.insert (theme.colours.accent.getARGB());

        // Brand rule of every look: the EQ wears the accent colour; the four modules differ.
        CHECK (theme.moduleColour (ModuleId::eq) == theme.colours.accent);
        std::set<juce::uint32> modules;
        for (const auto colour : theme.colours.module)
            modules.insert (colour.getARGB());
        CHECK (modules.size() == (size_t) numModules);
    }
    CHECK (keys.size() == (size_t) ui::numThemes);
    CHECK (names == std::set<juce::String> { "Oscuro", "Claro", juce::String (juce::CharPointer_UTF8 ("Ne\xc3\xb3n")), "Vintage" });
    CHECK (accents.size() == (size_t) ui::numThemes);

    // The gold signature stays in "Oscuro", the default; an unknown key falls back to it.
    CHECK (ui::Theme::dark().colours.accent == juce::Colour (0xffd4af37));
    CHECK (&ui::Theme::fromKey ("no-such-theme") == &ui::Theme::dark());
    CHECK (ui::Theme::get (ui::ThemeId::light).isLight);
    CHECK_FALSE (ui::Theme::dark().isLight);

    // Hover colours move away from the background in every look.
    const auto& light = ui::Theme::get (ui::ThemeId::light);
    const auto accent = light.colours.accent;
    CHECK (light.emphasised (accent, 0.3f).getPerceivedBrightness() < accent.getPerceivedBrightness());
    CHECK (ui::Theme::dark().emphasised (accent, 0.3f).getPerceivedBrightness() > accent.getPerceivedBrightness());
}

TEST_CASE ("Theme menu lists the four looks with the current one ticked", "[ui][theme][phase5]")
{
    std::optional<ui::ThemeId> chosen;
    const auto menu = ui::HeaderBar::makeThemeMenu (ui::ThemeId::neon, [&] (ui::ThemeId id) { chosen = id; });

    std::vector<juce::String> names;
    std::vector<bool> ticked;
    for (juce::PopupMenu::MenuItemIterator it (menu); it.next();)
    {
        names.push_back (it.getItem().text);
        ticked.push_back (it.getItem().isTicked);
        if (it.getItem().text == "Vintage")
            it.getItem().action();
    }
    CHECK (names == std::vector<juce::String> { "Oscuro", "Claro", juce::String (juce::CharPointer_UTF8 ("Ne\xc3\xb3n")), "Vintage" });
    CHECK (ticked == std::vector<bool> { false, false, true, false });
    CHECK (chosen == ui::ThemeId::vintage);
}

TEST_CASE ("The theme is a user preference: it switches every open window live and is remembered",
           "[ui][theme][phase5]")
{
    DefaultThemeAfterTest restore;
    PMelodiesProcessor first, second;
    prepareProcessor (first, 48000.0, 512, 2);
    prepareProcessor (second, 48000.0, 512, 2);
    auto editorA = openEditor (first);
    auto editorB = openEditor (second);
    REQUIRE (editorA != nullptr);
    REQUIRE (editorB != nullptr);
    CHECK (editorA->getTheme().id == ui::ThemeId::dark);

    // Changed in one window: both switch at once, and children see the new look.
    editorA->setTheme (ui::ThemeId::neon);
    CHECK (editorA->getTheme().id == ui::ThemeId::neon);
    CHECK (editorB->getTheme().id == ui::ThemeId::neon);
    CHECK (&ui::themeOf (editorB->getChainPanel()) == &ui::Theme::get (ui::ThemeId::neon));

    // It paints with the new colours (the header background is the panel token).
    const auto image = editorB->createComponentSnapshot ({ 0, 0, 10, 10 }, true, 1.0f);
    CHECK (image.getPixelAt (2, 2) == ui::Theme::get (ui::ThemeId::neon).colours.panel);

    // Stored in the preferences file, not in the project: a new window opens with it.
    CHECK (ui::Preferences::get().getFile().loadFileAsString().contains ("neon"));
    editorB.reset();
    auto editorC = openEditor (second);
    REQUIRE (editorC != nullptr);
    CHECK (editorC->getTheme().id == ui::ThemeId::neon);

    juce::MemoryBlock project;
    first.getStateInformation (project);
    CHECK_FALSE (project.toString().contains ("neon"));
}

TEST_CASE ("Every page takes the colours of the new theme, also when opened in it", "[ui][theme][phase5]")
{
    DefaultThemeAfterTest restore;
    PMelodiesProcessor processor;
    prepareProcessor (processor, 48000.0, 512, 2);

    const auto checkColours = [] (PMelodiesEditor& editor, const ui::Theme& theme)
    {
        auto& pages = editor.getModulePanel();
        CHECK (pages.getCompPanel().findKnob (param::id::compThreshold)->getAccentColour() == theme.moduleColour (ModuleId::compressor));
        CHECK (pages.getDistPanel().findKnob (param::id::distDrive)->getAccentColour() == theme.moduleColour (ModuleId::distortion));
        CHECK (pages.getSatPanel().getKnob (param::SatField::drive)->getAccentColour() == theme.moduleColour (ModuleId::saturation));
    };

    // Switched live.
    auto editor = openEditor (processor);
    editor->setTheme (ui::ThemeId::light);
    checkColours (*editor, ui::Theme::get (ui::ThemeId::light));
    editor->setTheme (ui::ThemeId::vintage);
    checkColours (*editor, ui::Theme::get (ui::ThemeId::vintage));

    // A window opened while the preference is already Vintage.
    editor.reset();
    editor = openEditor (processor);
    checkColours (*editor, ui::Theme::get (ui::ThemeId::vintage));
}

TEST_CASE ("Switching the theme does not change the audio", "[ui][theme][phase5]")
{
    DefaultThemeAfterTest restore;
    PMelodiesProcessor reference, themed;
    for (auto* p : { &reference, &themed })
    {
        prepareProcessor (*p, 48000.0, 512, 2);
        setParameter (*p, param::id::distortionEnabled, 1.0f);
    }
    auto editor = openEditor (themed);

    const auto input = makeNoise (2, 48000, 0.5f);
    const auto sizes = blockSizes (48000, 512);
    const auto expected = runProcessor (reference, input, sizes);
    const auto actual = runProcessor (themed, input, sizes, nullptr, [&] (int block, int)
                                      {
                                          editor->setTheme ((ui::ThemeId) (block % ui::numThemes));
                                          editor->refresh();
                                      });

    for (int ch = 0; ch < 2; ++ch)
        for (int i = 0; i < input.getNumSamples(); ++i)
            REQUIRE (actual.getSample (ch, i) == expected.getSample (ch, i));
}

TEST_CASE ("Snapshot of the themes for visual review", "[.snapshot]")
{
    DefaultThemeAfterTest restore;
    PMelodiesProcessor processor;
    prepareProcessor (processor, 48000.0, 512, 2);
    auto editor = openEditor (processor);
    runProcessor (processor, makeNoise (2, 48000, 0.3f), blockSizes (48000, 512));
    auto& eq = editor->getModulePanel().getEqPanel().getController();
    eq.createBand (dsp::eq::FilterType::lowCut, 32.0, 0.0);
    eq.setCharacter (eq.createBand (dsp::eq::FilterType::bell, 110.0, 4.5), pm::eq::Character::warm); // red zone
    eq.createBand (dsp::eq::FilterType::bell, 400.0, -4.0);
    eq.setCharacter (eq.createBand (dsp::eq::FilterType::highShelf, 8000.0, 3.0), pm::eq::Character::subtle);

    for (int i = 0; i < ui::numThemes; ++i)
    {
        editor->setTheme ((ui::ThemeId) i);
        const auto& key = editor->getTheme().key;
        int page = 1;
        for (const auto module : { ModuleId::eq, ModuleId::compressor, ModuleId::saturation, ModuleId::distortion })
        {
            editor->selectModule (module);
            runProcessor (processor, makeNoise (2, 9600, 0.3f), blockSizes (9600, 512));
            editor->refresh();
            savePng (editor->createComponentSnapshot (editor->getLocalBounds(), true, 1.0f),
                     "theme-" + key + "-" + juce::String (page++));
        }
    }
}
