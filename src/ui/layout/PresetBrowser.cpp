// SPDX-License-Identifier: AGPL-3.0-or-later
// Copyright (C) 2026 JoseFrMunoz
// This file is part of P.Melodies. See LICENSE for the full license text.

#include "ui/layout/PresetBrowser.h"

#include "ui/theme/LookAndFeel.h"

namespace pm::ui
{

namespace
{
juce::String text (const char* utf8) { return juce::String (juce::CharPointer_UTF8 (utf8)); }

constexpr int margin = 14;
constexpr int titleHeight = 52;
constexpr int footerHeight = 52;
constexpr int categoryWidth = 190;
constexpr int categoryRowHeight = 28;
constexpr int listHeaderHeight = 28;
constexpr int rowHeight = 30;

juce::StringArray filters()
{
    juce::StringArray names { presets::Manager::allFilter(), presets::Manager::favouritesFilter() };
    names.addArray (presets::category::all());
    return names;
}

void styleTextEditor (juce::TextEditor& editor, const Theme& theme, const juce::String& placeholder)
{
    editor.setFont (theme.ui (12.0f));
    editor.applyFontToAllText (theme.ui (12.0f));
    editor.setColour (juce::TextEditor::textColourId, theme.colours.text);
    editor.setTextToShowWhenEmpty (placeholder, theme.colours.textMuted);
    editor.setIndents (10, 7);
    editor.getProperties().set ("pmPersistentField", true);
}
} // namespace

//==============================================================================
class PresetBrowser::CategoryList final : public juce::Component
{
public:
    explicit CategoryList (PresetBrowser& b) : browser (b) {}

    void paint (juce::Graphics& g) override
    {
        const auto& theme = themeOf (*this);
        const auto& c = theme.colours;
        int y = 0;
        for (const auto& name : filters())
        {
            const auto row = juce::Rectangle<int> (0, y, getWidth(), categoryRowHeight);
            const auto selected = browser.manager.filterCategory == name;
            if (selected || row.contains (hover))
            {
                g.setColour (selected ? c.elevated : c.elevated.withAlpha (0.5f));
                g.fillRoundedRectangle (row.toFloat().reduced (0.0f, 1.0f), theme.metrics.radiusControl);
            }
            g.setColour (selected ? c.text : c.textSecondary);
            g.setFont (theme.ui (12.0f, selected ? Weight::medium : Weight::regular));
            g.drawText (name, row.withTrimmedLeft (10), juce::Justification::centredLeft, false);
            g.setColour (c.textMuted);
            g.setFont (theme.mono (11.0f, Weight::regular));
            g.drawText (juce::String (browser.getCount (name)), row.withTrimmedRight (10), juce::Justification::centredRight, false);
            y += categoryRowHeight;
        }
    }

    void mouseMove (const juce::MouseEvent& e) override { hover = e.getPosition(); repaint(); }
    void mouseExit (const juce::MouseEvent&) override { hover = { -1, -1 }; repaint(); }
    void mouseDown (const juce::MouseEvent& e) override
    {
        const auto index = e.y / categoryRowHeight;
        const auto names = filters();
        if (juce::isPositiveAndBelow (index, names.size()))
            browser.selectCategory (names[index]);
    }

private:
    PresetBrowser& browser;
    juce::Point<int> hover { -1, -1 };
};

//==============================================================================
class PresetBrowser::PresetList final : public juce::Component
{
public:
    explicit PresetList (PresetBrowser& b) : browser (b) {}

    std::vector<const presets::Preset*> rows;
    int selected = -1;

    void update()
    {
        rows = browser.manager.visiblePresets();
        selected = -1;
        for (size_t i = 0; i < rows.size(); ++i)
            if (rows[i]->key() == browser.manager.getCurrentKey())
                selected = (int) i;
        setSize (getWidth(), juce::jmax (1, (int) rows.size() * rowHeight));
        repaint();
    }

    juce::Rectangle<int> starArea (int row) const { return { getWidth() - 44, row * rowHeight, 36, rowHeight }; }

    void paint (juce::Graphics& g) override
    {
        const auto& theme = themeOf (*this);
        const auto& c = theme.colours;
        const auto categoryX = juce::jmax (220, getWidth() * 55 / 100);

        if (rows.empty())
        {
            g.setColour (c.textMuted);
            g.setFont (theme.ui (12.0f));
            g.drawText (text ("Ning\xc3\xban preset coincide."), getLocalBounds().withHeight (rowHeight * 2), juce::Justification::centred, false);
            return;
        }

        for (int i = 0; i < (int) rows.size(); ++i)
        {
            const auto& preset = *rows[(size_t) i];
            const auto row = juce::Rectangle<int> (0, i * rowHeight, getWidth(), rowHeight);
            const auto isCurrent = preset.key() == browser.manager.getCurrentKey();

            if (i == selected || isCurrent)
            {
                g.setColour (c.accent.withAlpha (isCurrent ? 0.12f : 0.06f));
                g.fillRect (row);
                if (isCurrent)
                {
                    g.setColour (c.accent);
                    g.fillRect (row.withWidth (3));
                }
            }
            else if (i == hover)
            {
                g.setColour (c.elevated.withAlpha (0.6f));
                g.fillRect (row);
            }
            g.setColour (c.borderSubtle);
            g.fillRect (row.withTop (row.getBottom() - 1));

            g.setColour (isCurrent ? c.text : c.textSecondary);
            g.setFont (theme.ui (12.5f, isCurrent ? Weight::medium : Weight::regular));
            g.drawText (preset.name, row.withTrimmedLeft (14).withRight (categoryX - 8), juce::Justification::centredLeft, true);
            g.setColour (c.textMuted);
            g.setFont (theme.ui (12.0f));
            auto categoryText = preset.category;
            if (! preset.factory)
                categoryText += text (" \xc2\xb7 m\xc3\xado");
            g.drawText (categoryText, row.withLeft (categoryX).withTrimmedRight (52), juce::Justification::centredLeft, true);

            const auto favourite = presets::Manager::isFavourite (preset);
            const auto star = starArea (i).toFloat();
            icons::draw (g, icons::Icon::star, star, 14.0f, favourite ? c.accent : (i == hover ? c.textMuted : c.textDim));
            if (favourite)
            {
                const auto box = juce::Rectangle<float> (14.0f, 14.0f).withCentre (star.getCentre());
                g.fillPath (icons::outline (icons::Icon::star), juce::AffineTransform::scale (14.0f / 16.0f).translated (box.getX(), box.getY()));
            }
        }
    }

    int rowAt (juce::Point<int> p) const { return p.y / rowHeight; }

    void mouseMove (const juce::MouseEvent& e) override { hover = rowAt (e.getPosition()); repaint(); }
    void mouseExit (const juce::MouseEvent&) override { hover = -1; repaint(); }

    void mouseDown (const juce::MouseEvent& e) override
    {
        const auto row = rowAt (e.getPosition());
        if (! juce::isPositiveAndBelow (row, (int) rows.size()))
            return;
        if (starArea (row).contains (e.getPosition()))
        {
            browser.toggleFavourite (row);
            return;
        }
        selected = row;
        repaint();
    }

    void mouseDoubleClick (const juce::MouseEvent& e) override
    {
        const auto row = rowAt (e.getPosition());
        if (juce::isPositiveAndBelow (row, (int) rows.size()) && ! starArea (row).contains (e.getPosition()))
            browser.loadRow (row);
    }

private:
    PresetBrowser& browser;
    int hover = -1;
};

//==============================================================================
class PresetBrowser::SaveCard final : public juce::Component
{
public:
    explicit SaveCard (PresetBrowser& b) : browser (b), categorySelector (presets::category::forSaving())
    {
        setWantsKeyboardFocus (false);
        name.setTitle ("Nombre del preset");
        name.onReturnKey = [this] { submit(); };
        name.onEscapeKey = [this] { browser.cancelSave(); };
        addAndMakeVisible (name);
        addAndMakeVisible (categorySelector);
        categorySelector.setCompact (true);
        cancel.onClick = [this] { browser.cancelSave(); };
        save.onClick = [this] { confirming ? browser.confirmOverwrite() : submit(); };
        save.setPrimary (true);
        addAndMakeVisible (cancel);
        addAndMakeVisible (save);
        lookAndFeelChanged();
    }

    void setUp (const juce::String& presetName, const juce::String& category)
    {
        name.setText (presetName, false);
        name.selectAll();
        const auto index = presets::category::forSaving().indexOf (category);
        categorySelector.setSelectedIndex (index >= 0 ? index : presets::category::forSaving().size() - 1, juce::dontSendNotification);
        setMessage ({}, false);
    }

    void setMessage (const juce::String& newMessage, bool askingToOverwrite)
    {
        message = newMessage;
        confirming = askingToOverwrite;
        save.setButtonText (confirming ? "Sobrescribir" : "Guardar");
        resized();
        repaint();
    }

    void submit() { browser.submitSave (name.getText(), presets::category::forSaving()[categorySelector.getSelectedIndex()]); }

    juce::Rectangle<int> card() const { return getLocalBounds().withSizeKeepingCentre (400, 200); }

    void lookAndFeelChanged() override { styleTextEditor (name, themeOf (*this), "Nombre"); }

    void paint (juce::Graphics& g) override
    {
        const auto& theme = themeOf (*this);
        const auto& c = theme.colours;
        g.fillAll (c.backdrop.withMultipliedAlpha (0.6f));
        const auto box = card();
        juce::DropShadow (c.shadow, 20, { 0, 6 }).drawForRectangle (g, box);
        g.setColour (c.panelRaised);
        g.fillRoundedRectangle (box.toFloat(), theme.metrics.radiusPanel);
        g.setColour (c.border);
        g.drawRoundedRectangle (box.toFloat().reduced (0.5f), theme.metrics.radiusPanel, 1.0f);

        auto inner = box.reduced (18, 14);
        g.setColour (c.text);
        g.setFont (theme.display (15.0f));
        g.drawText ("Guardar preset", inner.removeFromTop (24), juce::Justification::centredLeft, false);

        g.setFont (theme.label());
        g.setColour (c.textMuted);
        g.drawText ("NOMBRE", name.getBounds().translated (0, -16).withHeight (14), juce::Justification::centredLeft, false);
        g.drawText (text ("CATEGOR\xc3\x8d" "A"), categorySelector.getBounds().translated (0, -16).withHeight (14),
                    juce::Justification::centredLeft, false);

        if (message.isNotEmpty())
        {
            g.setColour (confirming ? c.text : c.danger);
            g.setFont (theme.ui (11.5f));
            g.drawFittedText (message, juce::Rectangle<int> (inner.getX(), save.getY(), cancel.getX() - inner.getX() - 8, save.getHeight()),
                              juce::Justification::centredLeft, 2);
        }
    }

    void resized() override
    {
        auto inner = card().reduced (18, 14);
        inner.removeFromTop (24 + 22);
        name.setBounds (inner.removeFromTop (30));
        inner.removeFromTop (22);
        const auto selectorSize = categorySelector.getPreferredBounds();
        categorySelector.setBounds (inner.removeFromTop (28).withWidth (juce::jmin (inner.getWidth(), selectorSize.getWidth())));
        auto buttons = inner.removeFromBottom (28);
        const auto saveWidth = save.getPreferredBounds().getWidth();
        save.setBounds (buttons.removeFromRight (saveWidth));
        buttons.removeFromRight (8);
        cancel.setBounds (buttons.removeFromRight (cancel.getPreferredBounds().getWidth()));
    }

    void mouseDown (const juce::MouseEvent& e) override
    {
        if (! card().contains (e.getPosition()))
            browser.cancelSave();
    }

    PresetBrowser& browser;
    juce::TextEditor name;
    SegmentedSelector categorySelector;
    PillButton cancel { "Cancelar" }, save { "Guardar" };
    juce::String message;
    bool confirming = false;
};

//==============================================================================
PresetBrowser::PresetBrowser (presets::Manager& m) : manager (m)
{
    setTitle ("Presets");
    setWantsKeyboardFocus (true);
    manager.getLibrary().rescan(); // files may have been added outside

    categories = std::make_unique<CategoryList> (*this);
    list = std::make_unique<PresetList> (*this);
    addAndMakeVisible (*categories);
    listViewport.setViewedComponent (list.get(), false);
    listViewport.setScrollBarsShown (true, false);
    listViewport.setScrollBarThickness (8);
    addAndMakeVisible (listViewport);

    search.setTitle ("Buscar presets");
    search.setText (manager.searchText, false);
    search.addListener (this);
    search.onEscapeKey = [this] { close(); };
    addAndMakeVisible (search);

    saveAsButton.setPrimary (true);
    saveAsButton.setTooltip (text ("Guardar como\xe2\x80\xa6\nGuarda el sonido actual con un nombre y una categor\xc3\xad" "a. "
                                   "Los de f\xc3\xa1" "brica no se sobrescriben."));
    saveAsButton.onClick = [this] { openSaveDialog(); };
    importButton.setTooltip (text ("Importar\nCopia un archivo .pmpreset a tu carpeta de presets y lo carga."));
    importButton.onClick = [this] { importPreset(); };
    folderButton.setTooltip (text ("Abrir carpeta\nAbre Documentos/P.Melodies/Presets en el explorador."));
    folderButton.onClick = [this]
    {
        const auto folder = manager.getLibrary().getUserFolder();
        folder.createDirectory();
        folder.startAsProcess();
    };
    for (auto* b : { &saveAsButton, &importButton, &folderButton })
        addAndMakeVisible (b);

    lookAndFeelChanged();
    refreshLists();
}

PresetBrowser::~PresetBrowser() { search.removeListener (this); }

juce::Rectangle<int> PresetBrowser::getPanelBounds() const { return getLocalBounds().reduced (margin); }

void PresetBrowser::refreshLists()
{
    list->update();
    categories->repaint();
    resized();
}

void PresetBrowser::selectCategory (const juce::String& category)
{
    manager.filterCategory = category;
    refreshLists();
}

void PresetBrowser::setSearchText (const juce::String& newText)
{
    search.setText (newText, true);
    manager.searchText = newText;
    refreshLists();
}

void PresetBrowser::textEditorTextChanged (juce::TextEditor&)
{
    manager.searchText = search.getText();
    refreshLists();
}

juce::StringArray PresetBrowser::getVisibleNames() const
{
    juce::StringArray names;
    for (const auto* preset : list->rows)
        names.add (preset->name);
    return names;
}

int PresetBrowser::getCount (const juce::String& category) const
{
    int count = 0;
    for (const auto& preset : manager.getLibrary().getPresets())
        if (manager.matches (preset, category, manager.searchText))
            ++count;
    return count;
}

void PresetBrowser::loadRow (int row)
{
    if (! juce::isPositiveAndBelow (row, (int) list->rows.size()))
        return;
    if (manager.load (*list->rows[(size_t) row]))
    {
        list->update();
        if (onPresetLoaded)
            onPresetLoaded();
    }
}

void PresetBrowser::toggleFavourite (int row)
{
    if (! juce::isPositiveAndBelow (row, (int) list->rows.size()))
        return;
    const auto& preset = *list->rows[(size_t) row];
    presets::Manager::setFavourite (preset, ! presets::Manager::isFavourite (preset));
    refreshLists();
}

void PresetBrowser::openSaveDialog()
{
    if (saveCard == nullptr)
    {
        saveCard = std::make_unique<SaveCard> (*this);
        addAndMakeVisible (*saveCard);
    }
    const auto category = manager.getCurrentCategory();
    saveCard->setUp (manager.getCurrentName(), presets::category::forSaving().contains (category) ? category : presets::category::mine());
    saveCard->setBounds (getLocalBounds());
    saveCard->toFront (false);
    if (isShowing())
        saveCard->name.grabKeyboardFocus();
}

juce::String PresetBrowser::submitSave (const juce::String& name, const juce::String& category)
{
    if (saveCard == nullptr)
        openSaveDialog();
    saveCard->name.setText (name, false);
    saveCard->categorySelector.setSelectedIndex (juce::jmax (0, presets::category::forSaving().indexOf (category)), juce::dontSendNotification);

    switch (manager.saveAs (name, category, false))
    {
        case presets::Library::SaveResult::saved:
            cancelSave();
            refreshLists();
            if (onPresetLoaded)
                onPresetLoaded();
            return {};
        case presets::Library::SaveResult::nameExists:
            saveCard->setMessage (text ("Ya tienes un preset \xc2\xab") + name.trim() + text ("\xc2\xbb. \xc2\xbfSobrescribirlo?"), true);
            break;
        case presets::Library::SaveResult::invalidName:
            saveCard->setMessage ("Escribe un nombre.", false);
            break;
        case presets::Library::SaveResult::failed:
            saveCard->setMessage (text ("No se pudo guardar en la carpeta de presets."), false);
            break;
    }
    return saveCard->message;
}

void PresetBrowser::confirmOverwrite()
{
    if (saveCard == nullptr)
        return;
    const auto category = presets::category::forSaving()[saveCard->categorySelector.getSelectedIndex()];
    if (manager.saveAs (saveCard->name.getText(), category, true) == presets::Library::SaveResult::saved)
    {
        cancelSave();
        refreshLists();
        if (onPresetLoaded)
            onPresetLoaded();
    }
    else
    {
        saveCard->setMessage (text ("No se pudo guardar en la carpeta de presets."), false);
    }
}

void PresetBrowser::cancelSave()
{
    // Deferred: this may run inside one of the card's own callbacks.
    if (saveCard == nullptr)
        return;
    saveCard->setVisible (false);
    juce::Component::SafePointer<PresetBrowser> safeThis (this);
    juce::MessageManager::callAsync ([safeThis]
                                     {
                                         if (safeThis != nullptr && safeThis->saveCard != nullptr && ! safeThis->saveCard->isVisible())
                                             safeThis->saveCard.reset();
                                     });
    if (isShowing())
        grabKeyboardFocus();
}

void PresetBrowser::importPreset()
{
    chooser = std::make_unique<juce::FileChooser> ("Importar preset", juce::File::getSpecialLocation (juce::File::userDocumentsDirectory),
                                                   "*" + presets::fileExtension);
    juce::Component::SafePointer<PresetBrowser> safeThis (this);
    chooser->launchAsync (juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectFiles,
                          [safeThis] (const juce::FileChooser& fc)
                          {
                              if (safeThis == nullptr || fc.getResult() == juce::File())
                                  return;
                              if (safeThis->manager.importAndLoad (fc.getResult()))
                              {
                                  safeThis->refreshLists();
                                  if (safeThis->onPresetLoaded)
                                      safeThis->onPresetLoaded();
                              }
                          });
}

void PresetBrowser::close()
{
    if (onClose)
        onClose();
}

void PresetBrowser::paint (juce::Graphics& g)
{
    const auto& theme = themeOf (*this);
    const auto& c = theme.colours;
    g.fillAll (c.backdrop);

    const auto box = panel.toFloat();
    juce::DropShadow (c.shadow, 24, { 0, 8 }).drawForRectangle (g, panel);
    g.setColour (c.panelRaised);
    g.fillRoundedRectangle (box, theme.metrics.radiusPanel);
    g.setColour (c.border);
    g.drawRoundedRectangle (box.reduced (0.5f), theme.metrics.radiusPanel, 1.0f);

    // Title, separators and the list header.
    g.setColour (c.text);
    g.setFont (theme.display (16.0f));
    g.drawText ("Presets", panel.withHeight (titleHeight).withTrimmedLeft (18), juce::Justification::centredLeft, false);

    g.setColour (c.border);
    g.fillRect (panel.getX(), panel.getY() + titleHeight, panel.getWidth(), 1);
    g.fillRect (panel.getX(), panel.getBottom() - footerHeight, panel.getWidth(), 1);
    g.fillRect (panel.getX() + categoryWidth, panel.getY() + titleHeight, 1, panel.getHeight() - titleHeight - footerHeight);

    const auto header = juce::Rectangle<int> (listViewport.getX(), panel.getY() + titleHeight + 1, list->getWidth(), listHeaderHeight);
    g.setColour (c.textMuted);
    g.setFont (theme.label());
    g.drawText ("NOMBRE", header.withTrimmedLeft (14), juce::Justification::centredLeft, false);
    g.drawText (text ("CATEGOR\xc3\x8d" "A"), header.withLeft (header.getX() + juce::jmax (220, list->getWidth() * 55 / 100)),
                juce::Justification::centredLeft, false);

    // Hint, bottom right.
    g.setColour (c.textMuted);
    g.setFont (theme.ui (11.0f));
    const auto hint = juce::Rectangle<int> (folderButton.getRight() + 12, panel.getBottom() - footerHeight, 0, footerHeight)
                          .withRight (panel.getRight() - 18);
    g.drawFittedText (text ("Doble clic para cargar\nLos de f\xc3\xa1" "brica no se sobrescriben"), hint, juce::Justification::centredRight, 2);
}

void PresetBrowser::paintOverChildren (juce::Graphics& g)
{
    // The search icon, inside the box.
    icons::draw (g, icons::Icon::search, search.getBounds().removeFromLeft (30).toFloat(), 14.0f, themeOf (*this).colours.textMuted);
}

void PresetBrowser::resized()
{
    panel = getPanelBounds();

    search.setBounds (panel.getRight() - 18 - 300, panel.getY() + 10, 300, 32);

    const auto body = juce::Rectangle<int> (panel.getX(), panel.getY() + titleHeight + 1, panel.getWidth(),
                                            panel.getHeight() - titleHeight - footerHeight - 1);
    categories->setBounds (body.getX() + 8, body.getY() + 8, categoryWidth - 16, filters().size() * categoryRowHeight);

    const auto listArea = body.withTrimmedLeft (categoryWidth + 1).withTrimmedTop (listHeaderHeight);
    listViewport.setBounds (listArea);
    list->setSize (listArea.getWidth() - (list->rows.size() * rowHeight > (size_t) listArea.getHeight() ? 8 : 0),
                   juce::jmax (1, (int) list->rows.size() * rowHeight));

    auto footer = juce::Rectangle<int> (panel.getX() + 18, panel.getBottom() - footerHeight, panel.getWidth() - 36, footerHeight);
    const auto place = [&] (PillButton& b)
    {
        const auto width = b.getPreferredBounds().getWidth();
        b.setBounds (footer.removeFromLeft (width).withSizeKeepingCentre (width, 30));
        footer.removeFromLeft (8);
    };
    place (saveAsButton);
    place (importButton);
    place (folderButton);

    if (saveCard != nullptr)
        saveCard->setBounds (getLocalBounds());
}

void PresetBrowser::lookAndFeelChanged() { styleTextEditor (search, themeOf (*this), "Buscar presets"); search.setIndents (30, 8); }

void PresetBrowser::mouseDown (const juce::MouseEvent& e)
{
    if (! panel.contains (e.getPosition()))
        close();
}

bool PresetBrowser::keyPressed (const juce::KeyPress& key)
{
    if (key == juce::KeyPress::escapeKey)
    {
        if (saveCard != nullptr)
            cancelSave();
        else
            close();
        return true;
    }
    return false;
}

} // namespace pm::ui
