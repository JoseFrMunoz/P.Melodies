// SPDX-License-Identifier: AGPL-3.0-or-later
// Copyright (C) 2026 JoseFrMunoz
// This file is part of P.Melodies. See LICENSE for the full license text.

#include "PluginEditor.h"

#include "PluginProcessor.h"

namespace pm
{

namespace
{
std::array<juce::RangedAudioParameter*, numModules> enabledParameters (PMelodiesProcessor& p)
{
    std::array<juce::RangedAudioParameter*, numModules> result {};
    for (int i = 0; i < numModules; ++i)
        result[(size_t) i] = p.getState().getParameter (param::moduleEnabledId (moduleAt (i)));
    return result;
}
} // namespace

PMelodiesEditor::PMelodiesEditor (PMelodiesProcessor& p)
    : juce::AudioProcessorEditor (p),
      processor (p),
      chainPanel (enabledParameters (p)),
      modulePanel (p),
      footer (p)
{
    lookAndFeel.setTheme (ui::Theme::fromKey (ui::Preferences::get().getThemeKey()));
    setLookAndFeel (&lookAndFeel);
    setTitle ("P.Melodies");
    ui::Preferences::get().addListener (this);

    // Knob value bubbles and other floating labels go into the root, so they scale with it.
    root.getProperties().set (ui::overlayHostProperty, true);
    root.setInterceptsMouseClicks (false, true);
    addAndMakeVisible (root);

    header.onSettingsClicked = [this] { showSettings (! isShowingSettings()); };
    header.onThemeClicked = [this] (juce::Component& button)
    {
        juce::Component::SafePointer<PMelodiesEditor> safeThis (this);
        ui::HeaderBar::makeThemeMenu (getTheme().id, [safeThis] (ui::ThemeId id)
                                      {
                                          if (safeThis != nullptr)
                                              safeThis->setTheme (id);
                                      })
            .showMenuAsync (juce::PopupMenu::Options().withTargetComponent (&button));
    };
    footer.onQualityClicked = [this] { showSettings (true); };
    chainPanel.onModuleSelected = [this] (ModuleId id) { selectModule (id); };
    modulePanel.onInfoClicked = [this] (ModuleId id) { showInfoCard (id); };
    chainPanel.statusText = [this] (ModuleId id) -> juce::String
    {
        if (id == ModuleId::compressor)
            return modulePanel.getCompPanel().chainStatus();
        if (id == ModuleId::saturation)
            return modulePanel.getSatPanel().chainStatus();
        if (id == ModuleId::distortion)
            return modulePanel.getDistPanel().chainStatus();
        const auto bands = modulePanel.getEqPanel().getController().getNumActiveBands();
        return bands == 0 ? juce::String ("Sin bandas") : juce::String (bands) + (bands == 1 ? " banda" : " bandas");
    };
    chainPanel.setOrder (processor.getChainOrder());
    chainPanel.onOrderChanged = [this] (const chain::Order& order)
    {
        processor.getHistory().recordAction ([this, order] { processor.setChainOrder (order); });
    };

    auto& history = processor.getHistory();
    header.onUndo = [this] { processor.getHistory().undo(); };
    header.onRedo = [this] { processor.getHistory().redo(); };
    history.onChange = [this] { header.setUndoState (processor.getHistory().canUndo(), processor.getHistory().canRedo()); };
    history.onChange();

    header.onSlotChosen = [this] (int slot) { processor.switchToSlot (slot); refresh(); };
    header.onCopySlot = [this] { processor.copyActiveSlotToOther(); };
    header.setActiveSlot (processor.getActiveSlot());

    header.onPresetMenu = [this] { showPresetBrowser (! isShowingPresetBrowser()); };
    header.onSavePreset = [this] { showPresetBrowser (true, true); };
    header.onPresetStep = [this] (int direction)
    {
        processor.getPresets().step (direction);
        refresh();
        refreshPresetName();
    };
    refreshPresetName();

    root.addAndMakeVisible (header);
    root.addAndMakeVisible (chainPanel);
    root.addAndMakeVisible (modulePanel);
    root.addAndMakeVisible (footer);

    selectModule (processor.getSelectedModule());

    applyPreferences();
    if (getWidth() == 0)
        setSize (baseWidth, baseHeight);

    lastRefresh = juce::Time::getMillisecondCounterHiRes();
    startTimerHz (refreshRateHz);
}

PMelodiesEditor::~PMelodiesEditor()
{
    stopTimer();
    processor.getHistory().onChange = nullptr;
    ui::Preferences::get().removeListener (this);
    settings.reset();
    presetBrowser.reset();
    infoCard.reset();
    tooltips.reset();
    setLookAndFeel (nullptr);
}

void PMelodiesEditor::paint (juce::Graphics& g)
{
    g.fillAll (lookAndFeel.getTheme().colours.background);
}

void PMelodiesEditor::resized()
{
    const auto& m = lookAndFeel.getTheme().metrics;
    root.setBounds (0, 0, baseWidth, baseHeight);
    root.setTransform (juce::AffineTransform::scale ((float) getWidth() / (float) baseWidth));
    auto area = root.getLocalBounds();

    header.setBounds (area.removeFromTop (m.headerHeight));
    footer.setBounds (area.removeFromBottom (m.footerHeight));
    chainPanel.setBounds (area.removeFromLeft (m.chainPanelWidth));
    modulePanel.setBounds (area);

    if (settings != nullptr)
        settings->setBounds (root.getLocalBounds().withTrimmedTop (m.headerHeight));
    if (presetBrowser != nullptr)
        presetBrowser->setBounds (root.getLocalBounds().withTrimmedTop (m.headerHeight));
    if (infoCard != nullptr)
        infoCard->setBounds (root.getLocalBounds().withTrimmedTop (m.headerHeight));
}

void PMelodiesEditor::selectModule (ModuleId id)
{
    processor.setSelectedModule (id);
    chainPanel.setSelectedModule (id);
    modulePanel.setModule (id);
}

void PMelodiesEditor::setTheme (ui::ThemeId id)
{
    ui::Preferences::get().setThemeKey (ui::Theme::get (id).key);
    applyPreferences(); // in case the preference was already stored (no change notification)
}

void PMelodiesEditor::preferencesChanged() { applyPreferences(); }

void PMelodiesEditor::applyPreferences()
{
    const auto& preferences = ui::Preferences::get();
    const auto key = preferences.getThemeKey();
    const auto& theme = ui::Theme::fromKey (key);
    if (&theme != &lookAndFeel.getTheme())
    {
        lookAndFeel.setTheme (theme);
        sendLookAndFeelChange();
    }

    const auto scale = preferences.getWindowScalePercent();
    const auto width = baseWidth * scale / 100, height = baseHeight * scale / 100;
    if (getWidth() != width || getHeight() != height)
        setSize (width, height);

    if (preferences.areTooltipsEnabled() != (tooltips != nullptr))
        tooltips = preferences.areTooltipsEnabled() ? std::make_unique<juce::TooltipWindow> (&root, 600) : nullptr;
}

void PMelodiesEditor::showSettings (bool shouldShow)
{
    if (shouldShow == isShowingSettings())
        return;

    if (shouldShow)
    {
        closeOverlays();
        settings = std::make_unique<ui::SettingsOverlay> (processor);
        settings->onClose = [this] { closeOverlaysLater(); };
        root.addAndMakeVisible (*settings);
        resized();
        settings->grabKeyboardFocus();
    }
    else
    {
        settings.reset();
    }

    header.setSettingsOpen (shouldShow);
}

void PMelodiesEditor::closeOverlaysLater()
{
    // Deferred: the overlay may be inside one of its own callbacks.
    juce::Component::SafePointer<PMelodiesEditor> safeThis (this);
    juce::MessageManager::callAsync ([safeThis]
                                     {
                                         if (safeThis != nullptr)
                                             safeThis->closeOverlays();
                                     });
}

void PMelodiesEditor::closeOverlays()
{
    showSettings (false);
    showPresetBrowser (false);
    showInfoCard (std::nullopt);
}

void PMelodiesEditor::showInfoCard (std::optional<ModuleId> module)
{
    if (! module.has_value())
    {
        infoCard.reset();
        return;
    }
    if (infoCard != nullptr && infoCard->getModule() == *module)
        return;

    showSettings (false);
    showPresetBrowser (false);
    infoCard = std::make_unique<ui::InfoCard> (*module);
    infoCard->onClose = [this] { closeOverlaysLater(); };
    root.addAndMakeVisible (*infoCard);
    resized();
    infoCard->grabKeyboardFocus();
}

void PMelodiesEditor::showPresetBrowser (bool shouldShow, bool saving)
{
    if (shouldShow && presetBrowser == nullptr)
    {
        showSettings (false);
        showInfoCard (std::nullopt);
        presetBrowser = std::make_unique<ui::PresetBrowser> (processor.getPresets());
        presetBrowser->onClose = [this] { closeOverlaysLater(); };
        presetBrowser->onPresetLoaded = [this]
        {
            refresh();
            refreshPresetName();
        };
        root.addAndMakeVisible (*presetBrowser);
        resized();
        presetBrowser->grabKeyboardFocus();
    }
    else if (! shouldShow)
    {
        presetBrowser.reset();
    }

    if (shouldShow && saving)
        presetBrowser->openSaveDialog();
    header.setPresetBrowserOpen (shouldShow);
}

void PMelodiesEditor::refreshPresetName()
{
    auto& presets = processor.getPresets();
    header.setPreset (presets.getCurrentCategory(), presets.getCurrentName(), presets.isModified());
}

bool PMelodiesEditor::keyPressed (const juce::KeyPress& key)
{
    // Esc closes menus and panels. No shortcut ever saves a preset (spec §8.2).
    if (key == juce::KeyPress::escapeKey && (isShowingSettings() || isShowingPresetBrowser() || infoCard != nullptr))
    {
        closeOverlays();
        return true;
    }

    const auto mods = key.getModifiers();

    // 1–4 open the modules in the order the chain shows them.
    if (! mods.isCommandDown() && ! mods.isCtrlDown() && ! mods.isAltDown())
    {
        const auto character = key.getTextCharacter();
        if (character >= '1' && character <= '0' + numModules)
        {
            closeOverlays();
            selectModule (processor.getChainOrder()[(size_t) (character - '1')]);
            return true;
        }
    }

    // A and B choose the slot of the A/B comparison.
    if (! mods.isCommandDown() && ! mods.isCtrlDown() && ! mods.isAltDown())
    {
        const auto character = juce::CharacterFunctions::toUpperCase (key.getTextCharacter());
        if (character == 'A' || character == 'B')
        {
            processor.switchToSlot (character == 'A' ? 0 : 1);
            refresh();
            return true;
        }
    }

    // Ctrl+Z undoes; Ctrl+Y or Ctrl+Shift+Z redoes (Cmd on macOS).
    if (mods.isCommandDown() && ! mods.isAltDown())
    {
        const auto code = juce::CharacterFunctions::toUpperCase ((juce::juce_wchar) key.getKeyCode());
        if (code == 'Z' && ! mods.isShiftDown())
        {
            processor.getHistory().undo();
            return true;
        }
        if (code == 'Y' || (code == 'Z' && mods.isShiftDown()))
        {
            processor.getHistory().redo();
            return true;
        }
    }
    return false;
}

void PMelodiesEditor::timerCallback()
{
    refresh();
}

void PMelodiesEditor::refresh()
{
    const auto now = juce::Time::getMillisecondCounterHiRes();
    const auto elapsed = juce::jlimit (0.0, 0.25, (now - lastRefresh) * 0.001);
    lastRefresh = now;
    footer.refresh (elapsed);
    modulePanel.refresh();
    chainPanel.refreshStatus();
    chainPanel.setOrder (processor.getChainOrder()); // a project loaded while open: the rows glide
    if (header.getShownSlot() != processor.getActiveSlot())
        header.setActiveSlot (processor.getActiveSlot());

    // The preset name and its asterisk, about 5 times a second (it compares the whole sound).
    if (++refreshCount % 6 == 0)
        refreshPresetName();
}

} // namespace pm
