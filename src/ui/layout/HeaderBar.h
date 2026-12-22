// SPDX-License-Identifier: AGPL-3.0-or-later
// Copyright (C) 2026 JoseFrMunoz
// This file is part of P.Melodies. See LICENSE for the full license text.

#pragma once

#include "ui/components/Buttons.h"
#include "ui/components/Dropdown.h"
#include "ui/components/SegmentedSelector.h"
#include "ui/theme/Theme.h"

#include <functional>

namespace pm::ui
{

/**
    Top bar: logo, presets (previous, menu, next, save), A/B with copy, undo/redo, theme and
    settings. The preset name opens the browser; the arrows walk its list.
*/
class HeaderBar final : public juce::Component
{
public:
    HeaderBar();

    std::function<void()> onSettingsClicked;
    std::function<void (juce::Component& button)> onThemeClicked;
    std::function<void()> onUndo, onRedo;
    std::function<void (int slot)> onSlotChosen;
    std::function<void()> onCopySlot;
    std::function<void()> onPresetMenu, onSavePreset;
    std::function<void (int direction)> onPresetStep;

    /** "Voz / Voz clara", with an asterisk when the sound was changed after loading it. */
    void setPreset (const juce::String& category, const juce::String& name, bool modified);
    juce::String getShownPreset() const { return presetMenu.getButtonText(); }
    void setPresetBrowserOpen (bool isOpen) { presetMenu.setToggleState (isOpen, juce::dontSendNotification); }

    /** Shows which A/B slot is active (0 = A, 1 = B). */
    void setActiveSlot (int slot);
    int getShownSlot() const noexcept { return abSelector.getSelectedIndex(); }

    /** Undo and redo are dimmed when there is nothing to undo or redo. */
    void setUndoState (bool canUndo, bool canRedo);

    void setSettingsOpen (bool isOpen) { settings.setActive (isOpen); }

    /** The menu of the theme button: the four looks, the current one ticked. */
    static juce::PopupMenu makeThemeMenu (ThemeId current, std::function<void (ThemeId)> onChosen);

    void paint (juce::Graphics&) override;
    void resized() override;

private:
    IconButton previousPreset { "Preset anterior", icons::Icon::chevronLeft };
    PillButton presetMenu { {} };
    IconButton nextPreset { "Preset siguiente", icons::Icon::chevronRight };
    IconButton savePreset { "Guardar preset", icons::Icon::save };
    SegmentedSelector abSelector { { "A", "B" } };
    IconButton copyAToB { "Copiar A en B", icons::Icon::copy };
    IconButton undo { "Deshacer", icons::Icon::undo };
    IconButton redo { "Rehacer", icons::Icon::redo };
    IconButton themeButton { "Tema de aspecto", icons::Icon::palette };
    IconButton settings { "Ajustes", icons::Icon::settings };

    juce::Rectangle<int> separatorA, separatorB;
};

} // namespace pm::ui
