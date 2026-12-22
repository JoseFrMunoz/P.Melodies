// SPDX-License-Identifier: AGPL-3.0-or-later
// Copyright (C) 2026 JoseFrMunoz
// This file is part of P.Melodies. See LICENSE for the full license text.

#include "core/UndoHistory.h"

#include "PluginProcessor.h"

namespace pm
{

UndoHistory::UndoHistory (PMelodiesProcessor& p) : processor (p)
{
    for (auto* parameter : processor.getParameters())
    {
        auto* ranged = dynamic_cast<juce::RangedAudioParameter*> (parameter);
        jassert (ranged != nullptr && ranged->getParameterIndex() == (int) parameters.size());
        parameters.push_back (ranged);
        parameter->addListener (this);
    }

    processor.getSatModulation().beforeEdit = [this] { aboutToChange(); };
}

UndoHistory::~UndoHistory()
{
    stopTimer();
    processor.getSatModulation().beforeEdit = nullptr;
    for (auto* parameter : parameters)
        parameter->removeListener (this);
}

UndoHistory::Snapshot UndoHistory::takeSnapshot() const
{
    Snapshot s;
    s.values.reserve (parameters.size());
    for (auto* p : parameters)
        s.values.push_back (p->getValue());
    s.chainOrder = chain::toText (processor.getChainOrder());
    s.modulation = processor.getSatModulation().get();
    s.otherSlot = processor.getOtherSlotSound().createCopy();
    return s;
}

void UndoHistory::open()
{
    if (openSnapshot.has_value())
        return;

    openSnapshot = takeSnapshot();
    touched.clear();
    everyParameterTouched = false;
    openSlot = processor.getActiveSlot();
    startTimerHz (30);
}

void UndoHistory::aboutToChange (bool everyParameter)
{
    if (restoring)
        return;
    open();
    everyParameterTouched = everyParameterTouched || everyParameter;
}

void UndoHistory::recordAction (const std::function<void()>& change, bool everyParameter)
{
    flush();
    aboutToChange (everyParameter);
    change();
    flush();
}

void UndoHistory::parameterGestureChanged (int parameterIndex, bool gestureIsStarting)
{
    // Gestures come from the interface (message thread). Hosts that automate do not use ours.
    if (restoring || ! juce::MessageManager::existsAndIsCurrentThread())
        return;

    if (gestureIsStarting)
    {
        open();
        touched.insert (parameterIndex);
        ++heldGestures;
    }
    else
    {
        heldGestures = juce::jmax (0, heldGestures - 1);
    }
}

void UndoHistory::timerCallback()
{
    if (heldGestures > 0 || juce::ModifierKeys::getCurrentModifiersRealtime().isAnyMouseButtonDown())
        return;
    flush();
}

void UndoHistory::flush()
{
    stopTimer();
    if (! openSnapshot.has_value())
        return;

    const auto before = std::move (*openSnapshot);
    openSnapshot.reset();
    heldGestures = 0;
    const auto after = takeSnapshot();

    Step step;
    step.slot = openSlot;
    for (size_t i = 0; i < parameters.size(); ++i)
    {
        if (! everyParameterTouched && touched.count ((int) i) == 0)
            continue;
        if (! juce::approximatelyEqual (before.values[i], after.values[i]))
        {
            step.before.emplace_back ((int) i, before.values[i]);
            step.after.emplace_back ((int) i, after.values[i]);
        }
    }
    if (before.chainOrder != after.chainOrder)
    {
        step.chainBefore = before.chainOrder;
        step.chainAfter = after.chainOrder;
    }
    if (! (before.modulation == after.modulation))
    {
        step.modulationBefore = before.modulation;
        step.modulationAfter = after.modulation;
    }

    if (! before.otherSlot.isEquivalentTo (after.otherSlot))
    {
        step.otherSlotBefore = before.otherSlot;
        step.otherSlotAfter = after.otherSlot;
    }

    if (step.before.empty() && ! step.chainBefore.has_value() && ! step.modulationBefore.has_value()
        && ! step.otherSlotBefore.has_value())
        return; // nothing changed (a click that set the same value)

    undoSteps.push_back (std::move (step));
    while ((int) undoSteps.size() > maxSteps)
        undoSteps.pop_front();
    redoSteps.clear();
    notify();
}

void UndoHistory::apply (const Step& step, bool useBefore)
{
    const juce::ScopedValueSetter<bool> guard (restoring, true);

    if (processor.getActiveSlot() != step.slot)
        processor.switchToSlot (step.slot);

    for (const auto& [index, value] : useBefore ? step.before : step.after)
    {
        auto* p = parameters[(size_t) index];
        p->beginChangeGesture();
        p->setValueNotifyingHost (value);
        p->endChangeGesture();
    }
    if (const auto& order = useBefore ? step.chainBefore : step.chainAfter; order.has_value())
        processor.setChainOrder (chain::fromText (*order));
    if (const auto& modulation = useBefore ? step.modulationBefore : step.modulationAfter; modulation.has_value())
        processor.getSatModulation().set (*modulation);
    if (const auto& other = useBefore ? step.otherSlotBefore : step.otherSlotAfter; other.has_value())
        processor.setOtherSlotSound (*other);
}

void UndoHistory::withoutRecording (const std::function<void()>& change)
{
    const juce::ScopedValueSetter<bool> guard (restoring, true);
    change();
}

void UndoHistory::undo()
{
    flush();
    if (undoSteps.empty())
        return;
    auto step = std::move (undoSteps.back());
    undoSteps.pop_back();
    apply (step, true);
    redoSteps.push_back (std::move (step));
    notify();
}

void UndoHistory::redo()
{
    flush();
    if (redoSteps.empty())
        return;
    auto step = std::move (redoSteps.back());
    redoSteps.pop_back();
    apply (step, false);
    undoSteps.push_back (std::move (step));
    notify();
}

void UndoHistory::clear()
{
    stopTimer();
    openSnapshot.reset();
    heldGestures = 0;
    undoSteps.clear();
    redoSteps.clear();
    notify();
}

void UndoHistory::notify()
{
    if (onChange)
        onChange();
}

} // namespace pm
