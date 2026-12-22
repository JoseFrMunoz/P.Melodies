// SPDX-License-Identifier: AGPL-3.0-or-later
// Copyright (C) 2026 JoseFrMunoz
// This file is part of P.Melodies. See LICENSE for the full license text.
//
// Phase 5: preset files, the factory presets, the current preset and the browser's list.

#include "TestHelpers.h"

#include "core/SoundState.h"
#include "presets/FactoryPresets.h"
#include "presets/PresetManager.h"
#include "ui/Preferences.h"

#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>

#include <map>
#include <set>

using namespace pm;
using namespace pmtest;

namespace
{
float valueOf (PMelodiesProcessor& p, const char* id)
{
    auto& parameter = *p.getState().getParameter (id);
    return parameter.convertFrom0to1 (parameter.getValue());
}

void drag (PMelodiesProcessor& p, const char* id, float value)
{
    auto& parameter = *p.getState().getParameter (id);
    parameter.beginChangeGesture();
    parameter.setValueNotifyingHost (parameter.convertTo0to1 (value));
    parameter.endChangeGesture();
}

/** An empty user folder for one test. */
struct ScratchFolder
{
    ScratchFolder() { folder.getFile().createDirectory(); }
    juce::File get() const { return folder.getFile(); }
    juce::TemporaryFile folder;
};

const presets::Preset& findByName (presets::Library& library, const juce::String& name, bool factory)
{
    for (const auto& p : library.getPresets())
        if (p.name == name && p.factory == factory)
            return p;
    FAIL ("no preset " << name);
    return library.getPresets().front();
}
} // namespace

TEST_CASE ("Factory presets: Init and four per category, all valid", "[preset][phase5]")
{
    const auto& list = presets::factoryPresets();
    REQUIRE (list.size() == 17);
    CHECK (list.front().name == "Por defecto");
    CHECK (list.front().category == presets::category::init);

    std::map<juce::String, int> perCategory;
    std::set<juce::String> names;
    for (const auto& preset : list)
    {
        ++perCategory[preset.category];
        names.insert (preset.name);
    }
    CHECK (names.size() == list.size());
    CHECK (perCategory[presets::category::init] == 1);
    for (const auto& c : { presets::category::voice, presets::category::bass808, presets::category::melody(), presets::category::drumBus() })
        CHECK (perCategory[c] == 4);

    // Every value names a real parameter of the sound and is inside its range (no typo is silently ignored).
    PMelodiesProcessor p;
    for (const auto& preset : list)
    {
        INFO (preset.name);
        for (const auto& entry : preset.sound)
        {
            if (! entry.hasType (sound::paramType))
                continue;
            const auto id = entry.getProperty (sound::idProperty).toString();
            auto* parameter = p.getState().getParameter (id);
            INFO (id);
            REQUIRE (parameter != nullptr);
            CHECK (sound::isSoundParameter (id));
            const auto range = parameter->getNormalisableRange();
            const auto value = (float) entry.getProperty (sound::valueProperty);
            CHECK (value >= range.start);
            CHECK (value <= range.end);
        }
        CHECK (chain::toText (chain::fromText (preset.sound.getProperty (sound::chainOrderProperty).toString()))
               == preset.sound.getProperty (sound::chainOrderProperty).toString());
    }
}

TEST_CASE ("Factory presets play safely: no silence, no runaway level", "[preset][phase5]")
{
    // A loud, full-range input (pink-ish noise plus a low tone): every preset must keep it
    // audible and within a sane level. The safety clipper is switched off so the presets
    // themselves are judged.
    auto input = makeNoise (2, 48000, 0.25f);
    const auto tone = makeSine (2, 48000, 55.0, 48000.0, 0.35f);
    for (int ch = 0; ch < 2; ++ch)
        input.addFrom (ch, 0, tone, ch, 0, input.getNumSamples());
    const auto inputRms = input.getRMSLevel (0, 0, input.getNumSamples());

    for (const auto& preset : presets::factoryPresets())
    {
        INFO (preset.name);
        PMelodiesProcessor p;
        prepareProcessor (p, 48000.0, 512, 2);
        setParameter (p, param::id::clipperEnabled, 0.0f);
        sound::apply (p, preset.sound);
        const auto output = runProcessor (p, input, blockSizes (input.getNumSamples(), 512));

        const auto rms = output.getRMSLevel (0, 24000, 24000);
        const auto peak = output.getMagnitude (0, output.getNumSamples());
        CHECK (std::isfinite (peak));
        CHECK (juce::Decibels::gainToDecibels (rms / inputRms) > -18.0f);
        CHECK (juce::Decibels::gainToDecibels (rms / inputRms) < 9.0f);
        CHECK (peak < 4.0f); // below +12 dBFS before the clipper
    }
}

TEST_CASE ("Preset files: save, read back, overwrite only when asked", "[preset][phase5]")
{
    ScratchFolder folder;
    PMelodiesProcessor p;
    presets::Manager manager (p, folder.get());
    auto& library = manager.getLibrary();
    CHECK (library.getPresets().size() == 17);

    drag (p, param::id::compThreshold, -21.0f);
    p.setChainOrder (chain::move (chain::defaultOrder(), 0, 2));
    REQUIRE (manager.saveAs ("Mi voz", presets::category::voice, false) == presets::Library::SaveResult::saved);

    // A readable XML file with a format version, in the user folder.
    const auto file = folder.get().getChildFile ("Mi voz.pmpreset");
    REQUIRE (file.existsAsFile());
    const auto xml = juce::XmlDocument::parse (file);
    REQUIRE (xml != nullptr);
    CHECK (xml->getTagName() == "PMelodiesPreset");
    CHECK (xml->getIntAttribute ("formatVersion") == presets::formatVersion);
    CHECK (xml->getStringAttribute ("category") == "Voz");
    CHECK (xml->getChildByName ("Sound") != nullptr);

    // It is now the current preset and it loads elsewhere as the same sound.
    CHECK (manager.getCurrentName() == "Mi voz");
    CHECK_FALSE (manager.isModified());
    PMelodiesProcessor other;
    presets::Manager otherManager (other, folder.get());
    REQUIRE (otherManager.load (findByName (otherManager.getLibrary(), "Mi voz", false)));
    CHECK (sound::isSameSound (sound::capture (other), sound::capture (p)));

    // The same name again: asks first.
    drag (p, param::id::compThreshold, -30.0f);
    CHECK (manager.saveAs ("mi VOZ", presets::category::voice, false) == presets::Library::SaveResult::nameExists);
    CHECK (manager.saveAs ("mi VOZ", presets::category::melody(), true) == presets::Library::SaveResult::saved);
    CHECK (folder.get().getNumberOfChildFiles (juce::File::findFiles) == 1);
    CHECK (findByName (library, "mi VOZ", false).category == presets::category::melody());

    CHECK (manager.saveAs ("   ", presets::category::voice, false) == presets::Library::SaveResult::invalidName);
}

TEST_CASE ("Factory presets are read-only: saving with their name creates a user copy", "[preset][phase5]")
{
    ScratchFolder folder;
    PMelodiesProcessor p;
    presets::Manager manager (p, folder.get());
    const juce::String pluck ("Pluck brillante");
    const auto& factory = findByName (manager.getLibrary(), pluck, true);
    const auto originalSound = manager.getLibrary().loadSound (factory).createCopy();

    REQUIRE (manager.load (factory));
    drag (p, param::id::distDrive, 30.0f);
    CHECK (manager.saveAs ("Pluck brillante", presets::category::melody(), false) == presets::Library::SaveResult::saved);

    auto& library = manager.getLibrary();
    CHECK (findByName (library, "Pluck brillante", true).factory);
    CHECK_FALSE (findByName (library, "Pluck brillante", false).factory);
    CHECK (library.loadSound (findByName (library, "Pluck brillante", true)).isEquivalentTo (originalSound));
    CHECK (manager.getCurrentKey() == "user/" + presets::category::melody() + "/Pluck brillante");
}

TEST_CASE ("Loading a preset: one undo step; quality and clipper stay; asterisk when modified", "[preset][undo][phase5]")
{
    ScratchFolder folder;
    PMelodiesProcessor p;
    presets::Manager manager (p, folder.get());
    setParameter (p, param::id::qualityOffline, 3.0f);
    setParameter (p, param::id::clipperCeiling, -1.5f);

    REQUIRE (manager.load (findByName (manager.getLibrary(), "808 agresivo", true)));
    p.getHistory().flush();
    CHECK (manager.getCurrentName() == "808 agresivo");
    CHECK (manager.getCurrentCategory() == "808");
    CHECK (valueOf (p, param::id::qualityOffline) == Catch::Approx (3.0f));
    CHECK (valueOf (p, param::id::clipperCeiling) == Catch::Approx (-1.5f));
    CHECK (valueOf (p, param::id::distDrive) == Catch::Approx (6.0f));
    CHECK (p.getHistory().getNumUndoSteps() == 1);
    CHECK_FALSE (manager.isModified());

    drag (p, param::id::distDrive, 9.0f);
    p.getHistory().flush();
    CHECK (manager.isModified());
    p.getHistory().undo();
    CHECK_FALSE (manager.isModified());

    // Undo the load: back to the default sound.
    p.getHistory().undo();
    CHECK (valueOf (p, param::id::distDrive) == Catch::Approx (0.0f));
}

TEST_CASE ("The current preset is saved with the project", "[preset][state][phase5]")
{
    ScratchFolder folder;
    juce::MemoryBlock project;
    {
        PMelodiesProcessor p;
        presets::Manager manager (p, folder.get());
        REQUIRE (manager.load (findByName (manager.getLibrary(), "Pad c" + juce::String (juce::CharPointer_UTF8 ("\xc3\xa1")) + "lido", true)));
        drag (p, param::id::outputGain, -2.0f);
        p.getStateInformation (project);
    }
    PMelodiesProcessor reopened;
    reopened.setStateInformation (project.getData(), (int) project.getSize());
    presets::Manager manager (reopened, folder.get());
    CHECK (manager.getCurrentName() == juce::String (juce::CharPointer_UTF8 ("Pad c\xc3\xa1lido")));
    CHECK (manager.isModified()); // the output was changed after loading it
}

TEST_CASE ("Browser list: categories, Mine, favourites, search; arrows walk it and wrap", "[preset][phase5]")
{
    ScratchFolder folder;
    PMelodiesProcessor p;
    presets::Manager manager (p, folder.get());
    REQUIRE (manager.saveAs ("Bajo mio", presets::category::bass808, false) == presets::Library::SaveResult::saved);

    const auto namesOf = [&]
    {
        juce::StringArray names;
        for (const auto* preset : manager.visiblePresets())
            names.add (preset->name);
        return names;
    };

    CHECK (namesOf().size() == 18);
    manager.filterCategory = "808";
    CHECK (namesOf().size() == 5); // the 4 factory ones and the user's
    manager.filterCategory = presets::category::mine();
    CHECK (namesOf() == juce::StringArray { "Bajo mio" }); // every user preset, whatever its category
    manager.filterCategory = presets::Manager::allFilter();
    manager.searchText = "voz";
    CHECK (namesOf().size() == 4);
    manager.searchText = "lo-fi";
    CHECK (namesOf() == juce::StringArray { "Voz lo-fi", "Piano lo-fi" });

    // Favourites are shared preferences.
    const juce::String padName (juce::CharPointer_UTF8 ("Pad c\xc3\xa1lido"));
    const auto& pad = findByName (manager.getLibrary(), padName, true);
    presets::Manager::setFavourite (pad, true);
    manager.searchText = {};
    manager.filterCategory = presets::Manager::favouritesFilter();
    CHECK (namesOf() == juce::StringArray { pad.name });
    presets::Manager::setFavourite (pad, false);
    CHECK (namesOf().isEmpty());

    // The arrows walk the visible list and wrap around.
    manager.filterCategory = "808";
    REQUIRE (manager.step (1));
    CHECK (manager.getCurrentName() == "808 con cuerpo");
    REQUIRE (manager.step (-1));
    CHECK (manager.getCurrentName() == "Bajo mio"); // wrapped to the end
    REQUIRE (manager.step (1));
    CHECK (manager.getCurrentName() == "808 con cuerpo");
}

TEST_CASE ("Import copies a preset into the user folder and loads it", "[preset][phase5]")
{
    ScratchFolder folder, elsewhere;
    PMelodiesProcessor p;
    drag (p, param::id::mix, 60.0f);
    const auto outside = elsewhere.get().getChildFile ("Compartido.pmpreset");
    REQUIRE (presets::makePresetTree ("Compartido", "Voz", sound::capture (p)).createXml()->writeTo (outside));

    PMelodiesProcessor q;
    presets::Manager manager (q, folder.get());
    REQUIRE (manager.importAndLoad (outside));
    CHECK (valueOf (q, param::id::mix) == Catch::Approx (60.0f));
    CHECK (manager.getCurrentName() == "Compartido");
    REQUIRE (manager.importAndLoad (outside)); // the name is taken: "Compartido 2"
    CHECK (manager.getCurrentName() == "Compartido 2");

    // Not a preset: refused.
    const auto junk = elsewhere.get().getChildFile ("junk.pmpreset");
    junk.replaceWithText ("<nothing/>");
    CHECK_FALSE (manager.importAndLoad (junk));
}

TEST_CASE ("Old projects and presets: the global EQ character becomes each band's character", "[preset][state][eq][character]")
{
    // Until 2026-12-22 the EQ had one "eqCharacter" for every band. Bands that exist take it;
    // empty slots stay Clean (a new band is born Clean).
    const auto bandCharacter = [] (PMelodiesProcessor& p, int band)
    { return juce::roundToInt (valueOf (p, param::eqBandId (band, param::EqField::character).toRawUTF8())); };
    const auto makeOld = [] (juce::ValueTree tree, const juce::Identifier& idProperty, const juce::Identifier& valueProperty)
    {
        for (int b = 0; b < eq::numBands; ++b)
            tree.removeChild (tree.getChildWithProperty (idProperty, param::eqBandId (b, param::EqField::character)), nullptr);
        auto type = tree.getChildWithProperty (idProperty, param::eqBandId (0, param::EqField::active)).getType();
        juce::ValueTree legacy (type);
        legacy.setProperty (idProperty, param::id::legacyEqCharacter, nullptr);
        legacy.setProperty (valueProperty, 2.0, nullptr); // Warm
        tree.appendChild (legacy, nullptr);
        return tree;
    };

    PMelodiesProcessor source;
    drag (source, param::eqBandId (0, param::EqField::active).toRawUTF8(), 1.0f);
    drag (source, param::eqBandId (2, param::EqField::active).toRawUTF8(), 1.0f);

    SECTION ("a project saved with state version 3")
    {
        auto tree = makeOld (source.getState().copyState(), "id", "value");
        tree.setProperty (PMelodiesProcessor::stateVersionProperty, 3, nullptr);
        juce::MemoryBlock data;
        juce::AudioProcessor::copyXmlToBinary (*tree.createXml(), data);

        PMelodiesProcessor reopened;
        reopened.setStateInformation (data.getData(), (int) data.getSize());
        CHECK (bandCharacter (reopened, 0) == 2);
        CHECK (bandCharacter (reopened, 1) == 0);
        CHECK (bandCharacter (reopened, 2) == 2);

        juce::MemoryBlock saved;
        reopened.getStateInformation (saved);
        const auto xml = juce::AudioProcessor::getXmlFromBinary (saved.getData(), (int) saved.getSize());
        REQUIRE (xml != nullptr);
        CHECK_FALSE (juce::ValueTree::fromXml (*xml).getChildWithProperty ("id", param::id::legacyEqCharacter).isValid());
        CHECK ((int) juce::ValueTree::fromXml (*xml).getProperty (PMelodiesProcessor::stateVersionProperty) == PMelodiesProcessor::stateVersion);
    }

    SECTION ("a sound (A/B slot or preset) and the preset's modified mark")
    {
        const auto oldSound = makeOld (sound::capture (source), sound::idProperty, sound::valueProperty);
        PMelodiesProcessor target;
        sound::apply (target, oldSound);
        CHECK (bandCharacter (target, 0) == 2);
        CHECK (bandCharacter (target, 1) == 0);
        CHECK (bandCharacter (target, 2) == 2);

        // A preset file in the old format loads without the "modified" asterisk.
        ScratchFolder folder, elsewhere;
        const auto file = elsewhere.get().getChildFile ("Antiguo.pmpreset");
        REQUIRE (presets::makePresetTree ("Antiguo", "Voz", oldSound).createXml()->writeTo (file));
        PMelodiesProcessor q;
        presets::Manager manager (q, folder.get());
        REQUIRE (manager.importAndLoad (file));
        CHECK (bandCharacter (q, 2) == 2);
        CHECK_FALSE (manager.isModified());
    }
}
