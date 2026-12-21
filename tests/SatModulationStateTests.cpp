// SPDX-License-Identifier: AGPL-3.0-or-later
// Copyright (C) 2026 JoseFrMunoz
// This file is part of P.Melodies. See LICENSE for the full license text.
//
// Phase 3 tests of the saturation's modulation in the plugin state (§12 «Saturación:
// modulación», answer 11): saved with the project and restored, not plugin parameters (nothing
// new in the host's automation list), older projects load with no modulation, damaged data is
// repaired, and the audio engine gets what the state says.

#include "ModulationHelpers.h"
#include "TestHelpers.h"

#include "core/SatModulationStore.h"

#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>

using namespace pm;
using namespace pmtest;
using namespace pm::sat::mod;

namespace
{
/** Every setting different from its default, for the round trips. */
Settings variedModulation()
{
    auto m = fullModulation (6, true);
    juce::Random random (17);
    for (auto& f : m.followers)
    {
        f.attackMs = 0.1f + 400.0f * random.nextFloat();
        f.releaseMs = 1.0f + 4000.0f * random.nextFloat();
    }
    for (auto& g : m.generators)
    {
        g.neutralSustain = random.nextBool();
        g.thresholdDb = -60.0f * random.nextFloat();
        g.delayMs = 100.0f * random.nextFloat();
        g.sustain = random.nextFloat();
        g.attackSlope = 2.0f * random.nextFloat() - 1.0f;
        g.decaySlope = 2.0f * random.nextFloat() - 1.0f;
        g.releaseSlope = 2.0f * random.nextFloat() - 1.0f;
    }
    for (auto& s : m.slots)
    {
        s.amount = random.nextFloat();
        s.inverted = random.nextBool();
        s.enabled = random.nextInt (4) != 0;
    }
    m.removeSlot (7); // a hole in the middle
    m.sanitise();
    return m;
}

juce::MemoryBlock save (PMelodiesProcessor& processor)
{
    juce::MemoryBlock data;
    processor.getStateInformation (data);
    return data;
}
} // namespace

TEST_CASE ("Saturation modulation state: tree round trip", "[state][sat][mod][phase3]")
{
    const auto m = variedModulation();
    CHECK (SatModulationStore::fromTree (SatModulationStore::toTree (m)) == m);
    CHECK (SatModulationStore::fromTree (SatModulationStore::toTree (Settings {})) == Settings {});
    CHECK (SatModulationStore::fromTree ({}) == Settings {});
}

TEST_CASE ("Saturation modulation state: saved with the project and restored", "[state][sat][mod][phase3]")
{
    PMelodiesProcessor original;
    const auto m = variedModulation();
    int changes = 0;
    original.getSatModulation().onChange = [&changes] { ++changes; };
    original.getSatModulation().set (m);
    CHECK (changes == 1);
    CHECK (original.getSatModulation().get() == m);
    CHECK (original.getSatModulation().readForAudio() == m);
    const auto data = save (original);

    PMelodiesProcessor restored;
    restored.getSatModulation().edit ([] (Settings& s) { s.addSource (true); }); // must not survive
    restored.setStateInformation (data.getData(), (int) data.getSize());
    CHECK (restored.getSatModulation().get() == m);
    CHECK (restored.getSatModulation().readForAudio() == m);

    // Saved again, the same text: nothing is lost or reordered in the trip.
    CHECK (save (restored) == data);
}

TEST_CASE ("Saturation modulation state: it is not made of parameters", "[state][sat][mod][phase3]")
{
    PMelodiesProcessor plain;
    PMelodiesProcessor modulated;
    modulated.getSatModulation().set (variedModulation());
    CHECK (plain.getParameters().size() == modulated.getParameters().size());
    for (auto* parameter : plain.getParameters())
    {
        const auto id = dynamic_cast<juce::RangedAudioParameter*> (parameter)->getParameterID();
        CHECK_FALSE (id.containsIgnoreCase ("mod"));
        CHECK_FALSE (id.containsIgnoreCase ("listen"));
    }
}

TEST_CASE ("Saturation modulation state: a project saved before the modulation loads without any", "[state][sat][mod][phase3]")
{
    PMelodiesProcessor original;
    setParameter (original, param::satBandId (0, param::SatField::drive), 7.0f);
    const auto saved = save (original);

    // Version 2: no modulation in the tree.
    auto xml = juce::AudioProcessor::getXmlFromBinary (saved.getData(), (int) saved.getSize());
    REQUIRE (xml != nullptr);
    auto tree = juce::ValueTree::fromXml (*xml);
    tree.removeChild (tree.getChildWithName (SatModulationStore::treeType), nullptr);
    tree.setProperty (PMelodiesProcessor::stateVersionProperty, 2, nullptr);
    juce::MemoryBlock oldDocument;
    juce::AudioProcessor::copyXmlToBinary (*tree.createXml(), oldDocument);

    PMelodiesProcessor restored;
    restored.getSatModulation().set (variedModulation()); // the instance had some: it goes
    restored.setStateInformation (oldDocument.getData(), (int) oldDocument.getSize());
    CHECK (restored.getSatModulation().get() == Settings {});
    CHECK (restored.getSatModulation().readForAudio() == Settings {});
    auto* drive = restored.getState().getParameter (param::satBandId (0, param::SatField::drive));
    CHECK (drive->convertFrom0to1 (drive->getValue()) == Catch::Approx (7.0f).margin (0.01));
    CHECK ((int) restored.getState().state.getProperty (PMelodiesProcessor::stateVersionProperty) == PMelodiesProcessor::stateVersion);
}

TEST_CASE ("Saturation modulation state: damaged data is repaired", "[state][sat][mod][phase3]")
{
    juce::ValueTree tree (SatModulationStore::treeType);
    const auto add = [&tree] (const juce::Identifier& type, std::initializer_list<std::pair<const char*, juce::var>> properties)
    {
        juce::ValueTree child (type);
        for (const auto& [name, value] : properties)
            child.setProperty (name, value, nullptr);
        tree.appendChild (child, nullptr);
    };
    add (SatModulationStore::followerType, { { "index", 1 }, { "input", "nowhere" }, { "attack", "fast" }, { "release", -5.0 } });
    add (SatModulationStore::followerType, { { "index", 1 }, { "attack", 3.0 } });   // the same follower twice
    add (SatModulationStore::followerType, { { "index", 9 } });                      // no follower 9
    add (SatModulationStore::generatorType, { { "index", 2 }, { "sustain", 5.0 }, { "threshold", -500.0 }, { "input", "band4" } });
    add (SatModulationStore::slotType, { { "index", 1 }, { "source", "follower1" }, { "target", "band" }, { "band", 2 }, { "field", "drive" }, { "amount", 9.0 } });
    add (SatModulationStore::slotType, { { "index", 2 }, { "source", "follower3" }, { "target", "band" }, { "band", 1 }, { "field", "mix" } });
    add (SatModulationStore::slotType, { { "index", 3 }, { "source", "generator2" }, { "target", "band" }, { "band", 1 }, { "field", "colour" } });
    add (SatModulationStore::slotType, { { "index", 4 }, { "source", "generator2" }, { "target", "slot" }, { "targetIndex", 1 } });
    add (SatModulationStore::slotType, { { "index", 40 }, { "source", "generator2" }, { "target", "crossover" }, { "targetIndex", 1 } });
    add (juce::Identifier ("Something"), { { "index", 1 } });

    const auto m = SatModulationStore::fromTree (tree);
    CHECK (m.followers[0].exists);
    CHECK (m.followers[0].input == inputMain);
    CHECK (m.followers[0].attackMs >= minFollowerAttackMs);
    CHECK (m.followers[0].releaseMs == Catch::Approx (minFollowerReleaseMs));
    CHECK_FALSE (m.followers[1].exists);
    CHECK (m.generators[1].exists);
    CHECK (m.generators[1].sustain == 1.0f);
    CHECK (m.generators[1].thresholdDb == minThresholdDb);
    CHECK (m.generators[1].input == bandInput (3));
    CHECK (m.slots[0].exists);
    CHECK (m.slots[0].target == Target::forBand (1, BandTarget::drive));
    CHECK (m.slots[0].amount == 1.0f);
    CHECK_FALSE (m.slots[1].exists); // follower 3 does not exist
    CHECK_FALSE (m.slots[2].exists); // no such knob
    CHECK (m.slots[3].exists);
    CHECK (m.slots[3].target == Target::forSlot (0));
    auto copy = m;
    copy.sanitise();
    CHECK (copy == m);

    // In a loaded state, the same.
    PMelodiesProcessor processor;
    auto state = processor.getState().copyState();
    state.removeChild (state.getChildWithName (SatModulationStore::treeType), nullptr);
    state.appendChild (tree.createCopy(), nullptr);
    juce::MemoryBlock data;
    juce::AudioProcessor::copyXmlToBinary (*state.createXml(), data);
    processor.setStateInformation (data.getData(), (int) data.getSize());
    CHECK (processor.getSatModulation().get() == m);
}

TEST_CASE ("Saturation modulation state: the engine plays what the state says", "[state][sat][mod][phase3]")
{
    PMelodiesProcessor processor;
    prepareProcessor (processor, 48000.0, 512, 2);
    auto& monitor = processor.getSaturationMonitor();
    juce::MidiBuffer midi;
    const auto play = [&] (float amplitude)
    {
        for (int i = 0; i < 40; ++i)
        {
            auto io = makeSine (2, 512, 1000.0, 48000.0, amplitude);
            processor.processBlock (io, midi);
        }
    };

    play (1.0f);
    CHECK_FALSE (monitor.sources[0].running.load());

    // A follower added from the interface runs in the engine; its slot reaches the band.
    processor.getSatModulation().edit ([] (Settings& s)
    {
        const auto ef = s.addSource (false);
        s.connect (ef, Target::forBand (0, BandTarget::level));
    });
    play (1.0f);
    CHECK (monitor.sources[0].running.load());
    CHECK (monitor.sources[0].output.load() == Catch::Approx (1.0f).margin (0.02));
    CHECK (monitor.destinations[(size_t) bandDestination (0, BandTarget::level)].load() == Catch::Approx (1.0f).margin (0.02));

    // Loading a project without modulation stops it.
    PMelodiesProcessor plain;
    const auto data = save (plain);
    processor.setStateInformation (data.getData(), (int) data.getSize());
    play (1.0f);
    CHECK_FALSE (monitor.sources[0].running.load());
    CHECK (monitor.destinations[(size_t) bandDestination (0, BandTarget::level)].load() < 0.0f);

    // Listening is interface state: not saved.
    processor.setSaturationListenSource (followerSource (0));
    PMelodiesProcessor other;
    const auto withListen = save (processor);
    other.setStateInformation (withListen.getData(), (int) withListen.getSize());
    CHECK (other.getSaturationListenSource() == -1);
}
