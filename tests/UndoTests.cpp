// SPDX-License-Identifier: AGPL-3.0-or-later
// Copyright (C) 2026 JoseFrMunoz
// This file is part of P.Melodies. See LICENSE for the full license text.
//
// Phase 5: the sound state (what presets and A/B hold) and undo/redo.

#include "TestHelpers.h"

#include "PluginEditor.h"
#include "core/SoundState.h"
#include "core/UndoHistory.h"
#include "ui/eq/EqPanel.h"

#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>

using namespace pm;
using namespace pmtest;

namespace
{
float valueOf (PMelodiesProcessor& p, const char* id)
{
    auto& parameter = *p.getState().getParameter (id);
    return parameter.convertFrom0to1 (parameter.getValue());
}

/** A knob drag as the interface does it: one gesture, many values. */
void drag (PMelodiesProcessor& p, const char* id, std::initializer_list<float> values)
{
    auto& parameter = *p.getState().getParameter (id);
    parameter.beginChangeGesture();
    for (const auto v : values)
        parameter.setValueNotifyingHost (parameter.convertTo0to1 (v));
    parameter.endChangeGesture();
}

/** A host automating a parameter: no gesture. */
void automate (PMelodiesProcessor& p, const char* id, float value)
{
    auto& parameter = *p.getState().getParameter (id);
    parameter.setValueNotifyingHost (parameter.convertTo0to1 (value));
}

struct EditorCloser
{
    void operator() (PMelodiesEditor* editor) const
    {
        editor->getAudioProcessor()->editorBeingDeleted (editor);
        delete editor;
    }
};
} // namespace

TEST_CASE ("Sound state: capture and apply round trip, project-wide settings untouched", "[state][preset][phase5]")
{
    PMelodiesProcessor source;
    setParameter (source, param::id::compThreshold, -24.0f);
    setParameter (source, param::id::distDrive, 18.0f);
    setParameter (source, param::id::outputGain, -3.0f);
    source.setChainOrder (chain::fromText ("distortion,eq,compressor,saturation"));
    REQUIRE (source.getChainOrder() != chain::defaultOrder());
    source.getSatModulation().edit ([] (sat::mod::Settings& m)
                                    { m.connect (m.addSource (false), sat::mod::Target::forBand (0, sat::mod::BandTarget::drive)); });
    setParameter (source, param::id::qualityOffline, 3.0f); // 16x: project-wide
    const auto sound = sound::capture (source);

    // Readable: real values and the chain order.
    CHECK (sound.getChildWithProperty (sound::idProperty, param::id::compThreshold).getProperty (sound::valueProperty) == juce::var (-24.0f));
    CHECK (sound.getProperty (sound::chainOrderProperty).toString() == chain::toText (source.getChainOrder()));
    CHECK_FALSE (sound.getChildWithProperty (sound::idProperty, param::id::qualityOffline).isValid());
    CHECK_FALSE (sound.getChildWithProperty (sound::idProperty, param::id::clipperCeiling).isValid());

    PMelodiesProcessor target;
    setParameter (target, param::eqBandId (0, param::EqField::character), 2.0f);     // not in the sound below: back to default
    setParameter (target, param::id::clipperCeiling, -2.0f); // project-wide: stays
    auto edited = sound.createCopy();
    edited.removeChild (edited.getChildWithProperty (sound::idProperty, param::eqBandId (0, param::EqField::character)), nullptr);
    sound::apply (target, edited);

    CHECK (valueOf (target, param::id::compThreshold) == Catch::Approx (-24.0f));
    CHECK (valueOf (target, param::id::distDrive) == Catch::Approx (18.0f));
    CHECK (valueOf (target, param::id::outputGain) == Catch::Approx (-3.0f));
    CHECK (valueOf (target, param::eqBandId (0, param::EqField::character).toRawUTF8()) == 0.0f);
    CHECK (valueOf (target, param::id::clipperCeiling) == Catch::Approx (-2.0f));
    CHECK (valueOf (target, param::id::qualityOffline) != Catch::Approx (3.0f));
    CHECK (target.getChainOrder() == source.getChainOrder());
    CHECK (target.getSatModulation().get() == source.getSatModulation().get());
    CHECK (sound::isSameSound (sound::capture (target), sound));

    // Out-of-range values are clamped, unknown ids ignored.
    auto odd = sound.createCopy();
    odd.getChildWithProperty (sound::idProperty, param::id::outputGain).setProperty (sound::valueProperty, 500.0f, nullptr);
    juce::ValueTree unknown (sound::paramType);
    unknown.setProperty (sound::idProperty, "noSuchParameter", nullptr).setProperty (sound::valueProperty, 1.0f, nullptr);
    odd.appendChild (unknown, nullptr);
    sound::apply (target, odd);
    CHECK (valueOf (target, param::id::outputGain) == target.getState().getParameter (param::id::outputGain)->getNormalisableRange().end);
}

TEST_CASE ("Undo: one drag is one step; undo and redo restore it", "[undo][phase5]")
{
    PMelodiesProcessor p;
    auto& history = p.getHistory();
    CHECK_FALSE (history.canUndo());

    drag (p, param::id::compThreshold, { -10.0f, -14.0f, -20.0f, -26.0f });
    history.flush();
    CHECK (history.getNumUndoSteps() == 1);

    history.undo();
    CHECK (valueOf (p, param::id::compThreshold) == Catch::Approx (0.0f).margin (0.01));
    CHECK (history.canRedo());
    history.redo();
    CHECK (valueOf (p, param::id::compThreshold) == Catch::Approx (-26.0f).margin (0.01));

    // Two drags made separately are two steps; a new change clears what could be redone.
    drag (p, param::id::compRatio, { 8.0f });
    history.flush();
    history.undo();
    CHECK (history.canRedo());
    drag (p, param::id::compMix, { 50.0f });
    history.flush();
    CHECK_FALSE (history.canRedo());
    CHECK (history.getNumUndoSteps() == 2);

    // A click that leaves the value as it was is no step.
    drag (p, param::id::compMix, { 50.0f });
    history.flush();
    CHECK (history.getNumUndoSteps() == 2);
}

TEST_CASE ("Undo: host automation is never recorded nor undone", "[undo][phase5]")
{
    PMelodiesProcessor p;
    auto& history = p.getHistory();

    automate (p, param::id::outputGain, -6.0f);
    history.flush();
    CHECK_FALSE (history.canUndo());

    // Automation moving during a drag of another knob stays when the drag is undone.
    auto& threshold = *p.getState().getParameter (param::id::compThreshold);
    threshold.beginChangeGesture();
    threshold.setValueNotifyingHost (threshold.convertTo0to1 (-30.0f));
    automate (p, param::id::outputGain, -9.0f);
    threshold.endChangeGesture();
    history.flush();
    history.undo();
    CHECK (valueOf (p, param::id::compThreshold) == Catch::Approx (0.0f).margin (0.01));
    CHECK (valueOf (p, param::id::outputGain) == Catch::Approx (-9.0f));
}

TEST_CASE ("Undo: everything done before the step closes is one step (a click that creates an EQ band)",
           "[undo][phase5]")
{
    PMelodiesProcessor p;
    std::unique_ptr<PMelodiesEditor, EditorCloser> editor (dynamic_cast<PMelodiesEditor*> (p.createEditorAndMakeActive()));
    auto& controller = editor->getModulePanel().getEqPanel().getController();
    auto& history = p.getHistory();

    controller.createBand (dsp::eq::FilterType::bell, 1000.0, 6.0); // several parameters
    history.flush();
    CHECK (history.getNumUndoSteps() == 1);
    CHECK (controller.getNumActiveBands() == 1);

    history.undo();
    CHECK (controller.getNumActiveBands() == 0);
    history.redo();
    CHECK (controller.getNumActiveBands() == 1);
}

TEST_CASE ("Undo: chain reorder and modulation edits are steps", "[undo][phase5]")
{
    PMelodiesProcessor p;
    auto& history = p.getHistory();
    const auto original = p.getChainOrder();

    history.aboutToChange();
    p.setChainOrder (chain::move (original, 0, 3));
    history.flush();

    p.getSatModulation().edit ([] (sat::mod::Settings& m) { m.addSource (true); });
    history.flush();
    CHECK (history.getNumUndoSteps() == 2);

    history.undo();
    CHECK (p.getSatModulation().get() == sat::mod::Settings {});
    CHECK (p.getChainOrder() == chain::move (original, 0, 3));
    history.undo();
    CHECK (p.getChainOrder() == original);
    history.redo();
    history.redo();
    CHECK (p.getChainOrder() == chain::move (original, 0, 3));
    CHECK_FALSE (p.getSatModulation().get() == sat::mod::Settings {});
}

TEST_CASE ("Undo: up to 100 steps; a project load clears the history", "[undo][phase5]")
{
    PMelodiesProcessor p;
    auto& history = p.getHistory();
    for (int i = 0; i < 120; ++i)
    {
        drag (p, param::id::outputGain, { (i % 2 == 0) ? -1.0f : -2.0f });
        history.flush();
    }
    CHECK (history.getNumUndoSteps() == UndoHistory::maxSteps);

    juce::MemoryBlock project;
    p.getStateInformation (project);
    p.setStateInformation (project.getData(), (int) project.getSize());
    CHECK_FALSE (history.canUndo());
    CHECK_FALSE (history.canRedo());
}

TEST_CASE ("Undo from the window: Ctrl+Z, Ctrl+Y and the header buttons", "[undo][ui][phase5]")
{
    PMelodiesProcessor p;
    std::unique_ptr<PMelodiesEditor, EditorCloser> editor (dynamic_cast<PMelodiesEditor*> (p.createEditorAndMakeActive()));
    auto& history = p.getHistory();

    drag (p, param::id::distDrive, { 12.0f });
    history.flush();

    const auto ctrl = juce::ModifierKeys::commandModifier;
    CHECK (editor->keyPressed (juce::KeyPress ('z', ctrl, 0)));
    CHECK (valueOf (p, param::id::distDrive) == Catch::Approx (0.0f).margin (0.01));
    CHECK (editor->keyPressed (juce::KeyPress ('y', ctrl, 0)));
    CHECK (valueOf (p, param::id::distDrive) == Catch::Approx (12.0f).margin (0.01));
    CHECK (editor->keyPressed (juce::KeyPress ('z', ctrl, 0)));
    CHECK (editor->keyPressed (juce::KeyPress ('z', ctrl | juce::ModifierKeys::shiftModifier, 0)));
    CHECK (valueOf (p, param::id::distDrive) == Catch::Approx (12.0f).margin (0.01));
    CHECK_FALSE (editor->keyPressed (juce::KeyPress ('s', ctrl, 0))); // no shortcut saves a preset
}

TEST_CASE ("Preset load, A/B copy and chain drop never merge with a gesture next to them", "[undo][phase5]")
{
    PMelodiesProcessor p;
    auto& history = p.getHistory();
    auto& output = *p.getState().getParameter (param::id::outputGain);
    const auto turnOutput = [&] (float db)
    {
        output.beginChangeGesture();
        output.setValueNotifyingHost (output.convertTo0to1 (db));
        output.endChangeGesture();
    };

    // A gesture whose step is still open (the timer has not closed it yet), then the actions.
    turnOutput (-2.0f);
    const auto& library = p.getPresets().getLibrary();
    REQUIRE (p.getPresets().load (library.getPresets()[1]));
    turnOutput (-4.0f);
    p.copyActiveSlotToOther();
    turnOutput (-6.0f);
    history.flush();
    CHECK (history.getNumUndoSteps() == 5);

    history.undo(); // -6
    CHECK (output.convertFrom0to1 (output.getValue()) == Catch::Approx (-4.0f));
    history.undo(); // the copy
    history.undo(); // -4
    history.undo(); // the preset
    CHECK (output.convertFrom0to1 (output.getValue()) == Catch::Approx (-2.0f));
    history.undo();
    CHECK (output.convertFrom0to1 (output.getValue()) == Catch::Approx (0.0f));
}
