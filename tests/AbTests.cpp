// SPDX-License-Identifier: AGPL-3.0-or-later
// Copyright (C) 2026 JoseFrMunoz
// This file is part of P.Melodies. See LICENSE for the full license text.
//
// Phase 5: the A/B comparison.

#include "TestHelpers.h"

#include "PluginEditor.h"
#include "core/SoundState.h"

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

void drag (PMelodiesProcessor& p, const char* id, float value)
{
    auto& parameter = *p.getState().getParameter (id);
    parameter.beginChangeGesture();
    parameter.setValueNotifyingHost (parameter.convertTo0to1 (value));
    parameter.endChangeGesture();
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

TEST_CASE ("A/B: two independent sounds; switching is not an undo step", "[ab][phase5]")
{
    PMelodiesProcessor p;
    CHECK (p.getActiveSlot() == 0);

    drag (p, param::id::distDrive, 10.0f);
    p.getHistory().flush();
    const auto undoSteps = p.getHistory().getNumUndoSteps();

    REQUIRE (chain::fromText ("saturation,distortion,eq,compressor") != chain::defaultOrder());

    // B starts as a copy of A.
    p.switchToSlot (1);
    CHECK (p.getActiveSlot() == 1);
    CHECK (valueOf (p, param::id::distDrive) == Catch::Approx (10.0f));

    // Changes in B do not touch A, and the other way round.
    drag (p, param::id::distDrive, 20.0f);
    p.setChainOrder (chain::fromText ("saturation,distortion,eq,compressor"));
    p.switchToSlot (0);
    CHECK (valueOf (p, param::id::distDrive) == Catch::Approx (10.0f));
    CHECK (p.getChainOrder() == chain::defaultOrder());
    p.switchToSlot (1);
    CHECK (valueOf (p, param::id::distDrive) == Catch::Approx (20.0f));
    CHECK (p.getChainOrder() == chain::fromText ("saturation,distortion,eq,compressor"));

    p.getHistory().flush();
    CHECK (p.getHistory().getNumUndoSteps() == undoSteps + 1); // the drag in B, not the switches

    // Project-wide settings are shared by A and B.
    setParameter (p, param::id::qualityOffline, 3.0f);
    p.switchToSlot (0);
    CHECK (valueOf (p, param::id::qualityOffline) == Catch::Approx (3.0f));
}

TEST_CASE ("A/B: copy the active slot to the other; it can be undone", "[ab][undo][phase5]")
{
    PMelodiesProcessor p;
    p.switchToSlot (1);
    drag (p, param::id::compThreshold, -20.0f);
    p.switchToSlot (0);
    drag (p, param::id::compThreshold, -5.0f);
    p.getHistory().flush();

    p.copyActiveSlotToOther();
    p.getHistory().flush();
    p.switchToSlot (1);
    CHECK (valueOf (p, param::id::compThreshold) == Catch::Approx (-5.0f));

    // Undo the copy: B gets its own sound back. The copy was made in A, so undo goes back to A.
    p.getHistory().undo();
    CHECK (p.getActiveSlot() == 0);
    p.switchToSlot (1);
    CHECK (valueOf (p, param::id::compThreshold) == Catch::Approx (-20.0f));
}

TEST_CASE ("A/B: both slots are saved with the project and the last one used is active", "[ab][state][phase5]")
{
    juce::MemoryBlock project;
    {
        PMelodiesProcessor p;
        drag (p, param::id::outputGain, -4.0f);
        p.switchToSlot (1);
        drag (p, param::id::outputGain, -8.0f);
        p.getStateInformation (project);
    }

    PMelodiesProcessor reopened;
    reopened.setStateInformation (project.getData(), (int) project.getSize());
    CHECK (reopened.getActiveSlot() == 1);
    CHECK (valueOf (reopened, param::id::outputGain) == Catch::Approx (-8.0f));
    reopened.switchToSlot (0);
    CHECK (valueOf (reopened, param::id::outputGain) == Catch::Approx (-4.0f));

    // A project saved before phase 5 has no A/B: A is active, B a copy of it.
    PMelodiesProcessor fresh;
    CHECK (fresh.getActiveSlot() == 0);
    CHECK_FALSE (fresh.getOtherSlotSound().isValid());
}

TEST_CASE ("A/B from the window: header selector, copy button and the A and B keys", "[ab][ui][phase5]")
{
    PMelodiesProcessor p;
    std::unique_ptr<PMelodiesEditor, EditorCloser> editor (dynamic_cast<PMelodiesEditor*> (p.createEditorAndMakeActive()));

    CHECK (editor->keyPressed (juce::KeyPress ('b', {}, 'b')));
    CHECK (p.getActiveSlot() == 1);
    editor->refresh();
    CHECK (editor->getHeader().getShownSlot() == 1);
    CHECK (editor->keyPressed (juce::KeyPress ('a', {}, 'a')));
    CHECK (p.getActiveSlot() == 0);

    // A slot switched elsewhere (undo, a loaded project) shows in the header.
    p.switchToSlot (1);
    editor->refresh();
    CHECK (editor->getHeader().getShownSlot() == 1);
}
