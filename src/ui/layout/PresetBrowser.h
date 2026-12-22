// SPDX-License-Identifier: AGPL-3.0-or-later
// Copyright (C) 2026 JoseFrMunoz
// This file is part of P.Melodies. See LICENSE for the full license text.

#pragma once

#include "presets/PresetManager.h"
#include "ui/components/Buttons.h"
#include "ui/components/SegmentedSelector.h"

#include <functional>
#include <memory>

namespace pm::ui
{

/**
    Preset browser (docs/design/html/05, P.P.'s phase 5 answers 3 and 4): search, categories with
    counts (Todos, Favoritos, Init, Voz, 808, Melodía, Bus de batería, Míos), the list with a star
    per preset, double click to load, and "Guardar como…", "Importar" and "Abrir carpeta".

    An overlay over the window below the header, like the settings: a click outside the panel or
    Esc closes it. "Guardar como…" asks for a name and a category in a card on top, and asks
    again before overwriting a user preset with the same name.
*/
class PresetBrowser final : public juce::Component, private juce::TextEditor::Listener
{
public:
    explicit PresetBrowser (presets::Manager& manager);
    ~PresetBrowser() override;

    std::function<void()> onClose;
    std::function<void()> onPresetLoaded;

    /** The save card, with the current preset's name filled in (also the header's save button). */
    void openSaveDialog();
    bool isSaveDialogOpen() const noexcept { return saveCard != nullptr; }

    // For tests (the same paths as the mouse).
    void selectCategory (const juce::String& category);
    void setSearchText (const juce::String& text);
    juce::StringArray getVisibleNames() const;
    int getCount (const juce::String& category) const;
    void loadRow (int row);
    void toggleFavourite (int row);
    /** The save card's fields and its Save button; returns what the card shows afterwards. */
    juce::String submitSave (const juce::String& name, const juce::String& category);
    void confirmOverwrite();
    void cancelSave();

    void paint (juce::Graphics&) override;
    void paintOverChildren (juce::Graphics&) override;
    void resized() override;
    void mouseDown (const juce::MouseEvent&) override;
    bool keyPressed (const juce::KeyPress&) override;
    void lookAndFeelChanged() override;

private:
    class CategoryList;
    class PresetList;
    class SaveCard;

    void textEditorTextChanged (juce::TextEditor&) override;
    void refreshLists();
    void close();
    void importPreset();

    juce::Rectangle<int> getPanelBounds() const;

    presets::Manager& manager;
    juce::TextEditor search;
    std::unique_ptr<CategoryList> categories;
    std::unique_ptr<PresetList> list;
    juce::Viewport listViewport;
    PillButton saveAsButton { juce::String (juce::CharPointer_UTF8 ("Guardar como\xe2\x80\xa6")) };
    PillButton importButton { "Importar" };
    PillButton folderButton { "Abrir carpeta" };
    std::unique_ptr<SaveCard> saveCard;
    std::unique_ptr<juce::FileChooser> chooser;
    juce::Rectangle<int> panel;
};

} // namespace pm::ui
