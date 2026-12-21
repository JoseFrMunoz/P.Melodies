// SPDX-License-Identifier: AGPL-3.0-or-later
// Copyright (C) 2026 JoseFrMunoz
// This file is part of P.Melodies. See LICENSE for the full license text.

#pragma once

#include "modules/sat/SatModulation.h"
#include "modules/sat/SatModulationMonitor.h"
#include "ui/components/Buttons.h"

#include <functional>
#include <memory>
#include <vector>

namespace pm
{
class SatModulationStore;
}

namespace pm::ui
{

/**
    The connections of one destination (design 08-05): "Drive · banda 2", then one row per
    connection that reaches it:

        [+] ● Seguidor 1   ━━━━━●━━━  60 %  ⏻ ×
          ↳ [+] ● Seguidor 2 ━━●━━━━  40 %  ⏻ ×     (Seguidor 2 modulates the amount of Seguidor 1)

    - ±: the sign (the modulation adds or subtracts).
    - The bar: the amount, 0–100 % of the knob's range. Click or drag; double click: 50 %.
    - ⏻ switches the connection off without losing it; × removes it.
    - ⋯: modulate the amount of a connection with another source (one level, §12 answer 5), or
      remove them all.
*/
class SlotPanel final : public juce::Component
{
public:
    SlotPanel (SatModulationStore& store, const sat::mod::Monitor& monitor, sat::mod::Target target);
    ~SlotPanel() override;

    const sat::mod::Target& getTarget() const noexcept { return target; }

    /** 30 times a second: connections changed elsewhere, amounts modulated now. */
    void refresh();

    /** Height for the rows it has now. */
    int getPreferredHeight() const;

    /** Nothing reaches the destination any more (the page closes the panel). */
    bool isEmpty() const noexcept { return rows.empty(); }

    static constexpr int width = 300;

    // For the tests.
    struct RowControls
    {
        int slot;
        bool meta;
        juce::Button* sign;
        juce::Component* amount;
        juce::Button* power;
        juce::Button* remove;
    };
    int getNumRows() const noexcept { return (int) rows.size(); }
    RowControls getRow (int index) const;
    juce::Button& getMoreButton() noexcept;
    juce::PopupMenu buildMoreMenu() const;
    void handleMoreMenuResult (int result);
    juce::String getFooter() const;

    void paint (juce::Graphics&) override;
    void resized() override;

private:
    class SignButton;
    class AmountBar;
    class MoreButton;
    struct Row;

    void rebuild();
    std::vector<std::pair<int, bool>> currentRows() const; // slot, meta

    SatModulationStore& store;
    const sat::mod::Monitor& monitor;
    const sat::mod::Target target;
    std::vector<std::unique_ptr<Row>> rows;
    std::vector<std::pair<int, bool>> shownRows;
    std::unique_ptr<MoreButton> more;
    sat::mod::Settings shown;
};

} // namespace pm::ui
