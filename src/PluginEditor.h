// SPDX-License-Identifier: AGPL-3.0-or-later
// Copyright (C) 2026 JoseFrMunoz
// This file is part of P.Melodies. See LICENSE for the full license text.

#pragma once

#include "ui/layout/ChainPanel.h"
#include "ui/layout/FooterBar.h"
#include "ui/layout/HeaderBar.h"
#include "ui/layout/InfoCard.h"
#include "ui/layout/ModulePanel.h"
#include "ui/layout/PresetBrowser.h"
#include "ui/layout/SettingsPanel.h"
#include "ui/Preferences.h"
#include "ui/theme/LookAndFeel.h"

#include <juce_audio_processors/juce_audio_processors.h>

#include <memory>
#include <optional>

namespace pm
{

class PMelodiesProcessor;

/**
    Plugin window (1000 × 512 at 100 %): header, chain panel on the left, selected module on the
    right and the global section in the footer. Everything lives in one root component laid out
    at the base size and scaled as a whole to the window size the user chose (75–150 %).
     The interface reads the audio thread's meters through
    atomics on a 30 Hz timer and never blocks the audio thread.
*/
class PMelodiesEditor final : public juce::AudioProcessorEditor, private juce::Timer, private ui::Preferences::Listener
{
public:
    explicit PMelodiesEditor (PMelodiesProcessor& processor);
    ~PMelodiesEditor() override;

    void paint (juce::Graphics& g) override;
    void resized() override;
    bool keyPressed (const juce::KeyPress& key) override;

    void showSettings (bool shouldShow);
    bool isShowingSettings() const noexcept { return settings != nullptr; }

    /** The preset browser over the window; `saving` opens its "Guardar como…" card straight away. */
    void showPresetBrowser (bool shouldShow, bool saving = false);
    bool isShowingPresetBrowser() const noexcept { return presetBrowser != nullptr; }

    /** The information card of a module over the window, or none. */
    void showInfoCard (std::optional<ModuleId> module);
    ui::InfoCard* getInfoCard() noexcept { return infoCard.get(); }

    /** Closes the settings, the preset browser and the information card. */
    void closeOverlays();

    void selectModule (ModuleId id);

    /** Changes the look of every open P.Melodies window and remembers it (user preference). */
    void setTheme (ui::ThemeId id);
    const ui::Theme& getTheme() const noexcept { return lookAndFeel.getTheme(); }

    /** Follows the plugin (meters, chain order…). The timer calls it 30 times a second; public for tests. */
    void refresh();

    // Access for tests and screenshots.
    ui::ChainPanel& getChainPanel() noexcept { return chainPanel; }
    ui::ModulePanel& getModulePanel() noexcept { return modulePanel; }
    ui::FooterBar& getFooter() noexcept { return footer; }
    ui::HeaderBar& getHeader() noexcept { return header; }
    ui::SettingsOverlay* getSettings() noexcept { return settings.get(); }
    ui::PresetBrowser* getPresetBrowser() noexcept { return presetBrowser.get(); }
    juce::Component& getRoot() noexcept { return root; }
    bool areTooltipsShown() const noexcept { return tooltips != nullptr; }

    static constexpr int baseWidth = 1000;
    static constexpr int baseHeight = 512;
    static constexpr int refreshRateHz = 30;

private:
    void timerCallback() override;
    void preferencesChanged() override;
    void applyPreferences();
    void refreshPresetName();
    void closeOverlaysLater();

    PMelodiesProcessor& processor;
    ui::LookAndFeel lookAndFeel;

    juce::Component root; // all the interface, at the base size; scaled to the window
    ui::HeaderBar header;
    ui::ChainPanel chainPanel;
    ui::ModulePanel modulePanel;
    ui::FooterBar footer;
    std::unique_ptr<ui::SettingsOverlay> settings;
    std::unique_ptr<ui::PresetBrowser> presetBrowser;
    std::unique_ptr<ui::InfoCard> infoCard;
    std::unique_ptr<juce::TooltipWindow> tooltips; // none while the user turns tooltips off

    double lastRefresh = 0.0;
    int refreshCount = 0;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (PMelodiesEditor)
};

} // namespace pm
