// SPDX-License-Identifier: AGPL-3.0-or-later
// Copyright (C) 2026 JoseFrMunoz
// This file is part of P.Melodies. See LICENSE for the full license text.

#pragma once

#include "modules/sat/SatModulation.h"

#include <juce_audio_processors/juce_audio_processors.h>

#include <deque>
#include <functional>
#include <optional>
#include <set>
#include <vector>

namespace pm
{
class PMelodiesProcessor;

/**
    Undo and redo (spec §8.2, P.P.'s phase 5 answer 6): one history of up to 100 steps per plugin
    instance, kept while the window is closed (not saved with the project).

    What is a step: everything the user does from pressing the mouse to releasing it (one knob
    drag, one click that creates a band and sets several parameters…), a typed value, a chain
    reorder, a modulation edit, a preset load and a copy between A and B. Host automation is
    never recorded: only parameters the interface touched (a "gesture") are compared, and a step
    stores the old and new values of those alone, so undoing it does not undo automation.

    How it works: the first change opens a step with a snapshot of the parameters, the chain order
    and the modulation. A timer closes it once no gesture is held and no mouse button is down;
    the step keeps only what differs. Message thread only.
*/
class UndoHistory final : private juce::AudioProcessorParameter::Listener, private juce::Timer
{
public:
    static constexpr int maxSteps = 100;

    explicit UndoHistory (PMelodiesProcessor& processor);
    ~UndoHistory() override;

    /**
        A change that is not a parameter gesture is about to happen (chain order, modulation,
        preset, A/B copy). everyParameter: the change sets parameters without gestures (a preset),
        so all of them are compared.
    */
    void aboutToChange (bool everyParameter = false);

    /** Closes the open step now (the timer does it in the plugin; tests call it). */
    void flush();

    /**
        One self-contained action as its own step (a preset load, an A/B copy, a chain drop): it
        closes whatever step is open, records the change and closes its step at once, so it
        never merges with a gesture made just before or after it.
    */
    void recordAction (const std::function<void()>& change, bool everyParameter = false);

    bool canUndo() const noexcept { return ! undoSteps.empty(); }
    bool canRedo() const noexcept { return ! redoSteps.empty(); }
    int getNumUndoSteps() const noexcept { return (int) undoSteps.size(); }
    void undo();
    void redo();
    void clear();

    /** After every change of canUndo()/canRedo(). */
    std::function<void()> onChange;

    /**
        Runs a change that is not a step (switching A/B): nothing it does is recorded. A/B (§12):
        a step remembers the slot it was made in, and undoing it switches back to that slot first.
    */
    void withoutRecording (const std::function<void()>& change);

private:
    struct Snapshot
    {
        std::vector<float> values; // normalised, by parameter index
        juce::String chainOrder;
        sat::mod::Settings modulation;
        juce::ValueTree otherSlot; // the inactive A/B slot (a copy)
    };

    struct Step
    {
        std::vector<std::pair<int, float>> before, after; // parameter index, normalised value
        std::optional<juce::String> chainBefore, chainAfter;
        std::optional<sat::mod::Settings> modulationBefore, modulationAfter;
        std::optional<juce::ValueTree> otherSlotBefore, otherSlotAfter; // copying A to B
        int slot = 0;
    };

    Snapshot takeSnapshot() const;
    void open();
    void apply (const Step& step, bool useBefore);
    void notify();

    void parameterValueChanged (int, float) override {}
    void parameterGestureChanged (int parameterIndex, bool gestureIsStarting) override;
    void timerCallback() override;

    PMelodiesProcessor& processor;
    std::vector<juce::RangedAudioParameter*> parameters;

    std::optional<Snapshot> openSnapshot;
    std::set<int> touched;
    bool everyParameterTouched = false;
    int openSlot = 0;
    int heldGestures = 0;
    bool restoring = false;

    std::deque<Step> undoSteps, redoSteps;
};

} // namespace pm
