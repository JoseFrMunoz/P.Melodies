// SPDX-License-Identifier: AGPL-3.0-or-later
// Copyright (C) 2026 JoseFrMunoz
// This file is part of P.Melodies. See LICENSE for the full license text.

#pragma once

#include "ui/components/Buttons.h"
#include "ui/components/Knob.h"
#include "ui/components/SegmentedSelector.h"
#include "ui/components/ToggleSwitch.h"
#include "ui/Preferences.h"
#include "ui/theme/Theme.h"

#include <array>
#include <functional>
#include <memory>

namespace pm
{
class PMelodiesProcessor;
}

namespace pm::ui
{

/**
    "Ajustes" panel (docs/design/html/05): window size, theme, the global quality (oversampling
    when playing and when exporting), the safety clipper with its ceiling, tooltips, and the
    version and licence. Window size, theme and tooltips are user preferences shared by every
    instance; quality and clipper are saved with the project.

    It is an overlay: a dimmed backdrop over the window and the panel on the right. Clicking the
    backdrop, the close button or pressing Esc closes it.
*/
/** A clickable card with a theme's swatches and name; lit when it is the current theme. */
class ThemeCard final : public juce::Button
{
public:
    explicit ThemeCard (ThemeId id);

    void paintButton (juce::Graphics&, bool isMouseOver, bool isButtonDown) override;

    const ThemeId id;
};

class SettingsOverlay final : public juce::Component, private Preferences::Listener
{
public:
    explicit SettingsOverlay (PMelodiesProcessor& processor);
    ~SettingsOverlay() override;

    std::function<void()> onClose;

    juce::Rectangle<int> getPanelBounds() const;

    // Access for tests.
    SegmentedSelector& getWindowSizeSelector() noexcept { return windowSize; }
    ThemeCard& getThemeCard (ThemeId id) noexcept { return *themeCards[(size_t) id]; }
    ToggleSwitch& getTooltipsSwitch() noexcept { return tooltipsSwitch; }

    void paint (juce::Graphics&) override;
    void resized() override;
    void mouseDown (const juce::MouseEvent&) override;
    bool keyPressed (const juce::KeyPress&) override;

private:
    void close();
    void preferencesChanged() override;

    IconButton closeButton { "Cerrar ajustes", icons::Icon::close, 14.0f };
    SegmentedSelector windowSize;
    std::array<std::unique_ptr<ThemeCard>, numThemes> themeCards;
    SegmentedSelector realtimeQuality;
    SegmentedSelector offlineQuality;
    ToggleSwitch clipperSwitch;
    Knob ceiling;
    ToggleSwitch tooltipsSwitch;
    juce::HyperlinkButton repositoryLink;

    juce::Rectangle<int> panel;
};

} // namespace pm::ui
