// SPDX-License-Identifier: AGPL-3.0-or-later
// Copyright (C) 2026 JoseFrMunoz
// This file is part of P.Melodies. See LICENSE for the full license text.

#include "ui/sat/SatPanel.h"

#include "PluginProcessor.h"
#include "core/SatModulationStore.h"
#include "core/ValueFormat.h"
#include "ui/Icons.h"
#include "ui/theme/LookAndFeel.h"

namespace pm::ui
{

namespace
{
using param::SatField;

juce::String text (const char* utf8) { return juce::String (juce::CharPointer_UTF8 (utf8)); }

struct KnobSpec
{
    SatField field;
    const char* label; // UTF-8
    const char* help;  // UTF-8
    bool tone;
};

const std::array<KnobSpec, 10> knobSpecs { {
    { SatField::drive, "Drive",
      "Drive\nCu\xc3\xa1nto se empuja la banda contra la curva del estilo. El volumen se compensa solo: subirlo cambia el "
      "car\xc3\xa1" "cter m\xc3\xa1s que el nivel. Tambi\xc3\xa9n se cambia arrastrando arriba o abajo dentro de la banda.",
      false },
    { SatField::mix, "Mix", "Mix\nMezcla la banda saturada con la limpia.", false },
    { SatField::feedback, "Feedback",
      "Feedback\nDevuelve la salida de la banda a su entrada por un filtro que resuena en Frec. FB. Al 100 % puede sostener "
      "un pitido mientras suena la m\xc3\xbasica; al parar, se apaga en menos de un segundo.",
      false },
    { SatField::feedbackFrequency, "Frec. FB", "Frec. FB\nFrecuencia a la que resuena el feedback.", false },
    { SatField::dynamics, "Dynamics",
      "Dynamics\nEl drive sigue al nivel de la banda. En positivo, los golpes saturan m\xc3\xa1s; en negativo, salen m\xc3\xa1s "
      "limpios. A \xc2\xb1" "100, medio dB de drive por cada dB de nivel por encima o por debajo de \xe2\x88\x92" "18 dBFS, "
      "hasta \xc2\xb1" "12 dB.",
      false },
    { SatField::level, "Nivel",
      "Nivel\nVolumen de salida de la banda. Tambi\xc3\xa9n se cambia arrastrando el punto de su l\xc3\xadnea en la pantalla.",
      false },
    { SatField::low, "Graves", "Graves\nEstante a 100 Hz, despu\xc3\xa9s de saturar.", true },
    { SatField::mid, "Medios", "Medios\nCampana a 1 kHz, despu\xc3\xa9s de saturar.", true },
    { SatField::high, "Agudos", "Agudos\nEstante a 8 kHz, despu\xc3\xa9s de saturar.", true },
    { SatField::presence, "Presencia", "Presencia\nCampana a 4 kHz, despu\xc3\xa9s de saturar.", true },
} };

juce::String signedValue (float v, int decimals)
{
    return (v > 0.5f * std::pow (10.0f, (float) -decimals) ? "+" : "") + format::number (v, decimals, true);
}

} // namespace

//==============================================================================
/** The style of the selected band, as a button that opens the grid (design 03 and 03b). */
class SatPanel::StyleButton final : public juce::Button
{
public:
    StyleButton() : juce::Button ("Estilo") {}

    void setOpen (bool shouldBeOpen)
    {
        open = shouldBeOpen;
        repaint();
    }

    void paintButton (juce::Graphics& g, bool isMouseOver, bool) override
    {
        const auto& theme = themeOf (*this);
        const auto& c = theme.colours;
        const auto bounds = getLocalBounds().toFloat().reduced (0.5f);
        g.setColour (isMouseOver ? c.elevatedHigh : c.elevated);
        g.fillRoundedRectangle (bounds, 6.0f);
        g.setColour (theme.moduleColour (ModuleId::saturation));
        g.drawRoundedRectangle (bounds, 6.0f, 1.0f);

        auto area = getLocalBounds().reduced (10, 0);
        const auto chevron = area.removeFromRight (14).toFloat();
        g.setColour (c.textSecondary);
        g.setFont (theme.ui (12.0f, Weight::medium));
        g.drawText (getButtonText(), area, juce::Justification::centredLeft, true);

        juce::Graphics::ScopedSaveState state (g);
        if (open)
            g.addTransform (juce::AffineTransform::verticalFlip ((float) getHeight()));
        icons::draw (g, icons::Icon::chevronDown, chevron, 14.0f, c.textSecondary);
    }

private:
    bool open = false;
};

/** Covers the page while the style grid is open: a click outside the grid closes it. */
class SatPanel::MenuLayer final : public juce::Component
{
public:
    explicit MenuLayer (SatPanel& p) : panel (p)
    {
        setTitle ("Estilos");
        addAndMakeVisible (menu);
        menu.onChoose = [this] (dsp::sat::Style style)
        {
            panel.controller.setValue (panel.controller.getSelectedBand(), SatField::style, (float) style);
            panel.closeStyleMenu();
        };
        menu.onClose = [this] { panel.closeStyleMenu(); };
    }

    void mouseDown (const juce::MouseEvent&) override { panel.closeStyleMenu(); }

    StyleMenu menu;

private:
    SatPanel& panel;
};

/** Covers the page while the menu of "+ Modulación" is open: a click outside it closes it. */
class SatPanel::AddMenuLayer final : public juce::Component
{
public:
    explicit AddMenuLayer (SatPanel& p) : panel (p)
    {
        setTitle (text ("A\xc3\xb1" "adir modulaci\xc3\xb3n"));
        addAndMakeVisible (menu);
        menu.onChoose = [this] (bool generator)
        {
            auto& owner = panel;
            owner.closeAddSourceMenu();
            owner.addSource (generator);
        };
        menu.onClose = [this] { panel.closeAddSourceMenu(); };
    }

    void mouseDown (const juce::MouseEvent&) override { panel.closeAddSourceMenu(); }

    AddSourceMenu menu;

private:
    SatPanel& panel;
};

//==============================================================================
SatPanel::SatPanel (PMelodiesProcessor& p)
    : processor (p),
      controller (p),
      oversampling (param::satOversamplingNames()),
      addBand ("Banda"),
      display (controller),
      styleButton (std::make_unique<StyleButton>()),
      solo ("Solo"),
      modulationRow (p)
{
    setTitle (text ("Saturaci\xc3\xb3n multibanda"));
    auto& state = processor.getState();

    oversampling.attachTo (*state.getParameter (param::id::satOversampling));
    oversampling.setTooltip (text ("Oversampling\nProcesa la saturaci\xc3\xb3n a 2, 4 u 8 veces la frecuencia de muestreo para "
                                   "reducir el aliasing. Si la calidad global es mayor, manda la global. La latencia del "
                                   "plugin no cambia."));

    addBand.setIcon (icons::Icon::plus);
    addBand.setTooltip (text ("A\xc3\xb1" "adir banda\nDivide la banda seleccionada por la mitad; la nueva copia sus "
                              "ajustes. Hasta 6 bandas. Tambi\xc3\xa9n con doble clic en la pantalla, donde quieras el corte."));
    addBand.onClick = [this]
    {
        controller.addBand();
        refresh();
    };

    styleButton->setTooltip (text ("Estilo de la banda\nCon drive a 0 ning\xc3\xban estilo cambia el sonido; su car\xc3\xa1" "cter "
                                   "crece con el drive."));
    styleButton->onClick = [this] { isStyleMenuOpen() ? closeStyleMenu() : openStyleMenu(); };

    solo.setTooltip (text ("Solo\nEscucha solo esta banda (puede haber varias en solo). Un clic lo deja activado; mantenerlo "
                           "pulsado lo activa solo mientras lo pulsas. No se guarda."));
    solo.onChange = [this] (bool on) { controller.setSoloed (shownBand, on); };

    controller.onSelectionChanged = [this] { rebuildBandControls(); };
    display.onStyleMenuRequested = [this] (juce::Rectangle<int> anchor) { openStyleMenu (anchor + display.getPosition()); };

    modulationRow.onAddClicked = [this] { addMenuLayer != nullptr ? closeAddSourceMenu() : openAddSourceMenu(); };
    modulationRow.onSourceClicked = [this] (int source)
    {
        if (sourceEditor != nullptr && sourceEditor->getSource() == source)
            closeSourceEditor();
        else
            openSourceEditor (source);
    };

    for (auto* c : std::initializer_list<juce::Component*> { &oversampling, &addBand, &display, styleButton.get(), &solo, &modulationRow })
        addAndMakeVisible (c);

    rebuildBandControls();
    refresh();
}

SatPanel::~SatPanel()
{
    // Closing the window never leaves bands in solo, or a source being heard, behind the user's back.
    processor.setSaturationSoloMask (0);
    processor.setSaturationListenSource (-1);
}

float SatPanel::read (const char* parameterId) const
{
    const auto* value = processor.getState().getRawParameterValue (parameterId);
    return value != nullptr ? value->load() : 0.0f;
}

juce::Button& SatPanel::getStyleButton() noexcept { return *styleButton; }

StyleMenu* SatPanel::getStyleMenu() noexcept { return menuLayer != nullptr ? &menuLayer->menu : nullptr; }

Knob* SatPanel::getKnob (SatField field) const { return knobs[(size_t) field].get(); }

juce::String SatPanel::subtitle() const
{
    return juce::String (controller.getNumBands()) + " de " + juce::String (sat::maxBands) + " bandas";
}

juce::String SatPanel::chainStatus() const
{
    const auto count = controller.getNumBands();
    return juce::String (count) + (count == 1 ? " banda" : " bandas");
}

void SatPanel::rebuildBandControls()
{
    closeStyleMenu();
    shownBand = controller.getSelectedBand();
    const auto copper = themeOf (*this).moduleColour (ModuleId::saturation);

    for (const auto& spec : knobSpecs)
    {
        auto& knob = knobs[(size_t) spec.field];
        knob = std::make_unique<Knob> (controller.parameter (shownBand, spec.field), text (spec.label),
                                       spec.tone ? Knob::Style::inlineRow : Knob::Style::standard);
        knob->setAccentColour (copper);
        knob->setTooltip (text (spec.help));
        addAndMakeVisible (*knob);
    }

    knobs[(size_t) SatField::drive]->setFormatter ([] (float v) { return format::number (v, 1) + " dB"; });
    knobs[(size_t) SatField::mix]->setFormatter ([] (float v) { return format::percent (v); });
    knobs[(size_t) SatField::feedback]->setFormatter ([] (float v) { return format::percent (v); });
    knobs[(size_t) SatField::feedbackFrequency]->setFormatter ([] (float v) { return format::frequency (v); });
    knobs[(size_t) SatField::dynamics]->setFormatter ([] (float v) { return signedValue (v, 0); });
    knobs[(size_t) SatField::level]->setFormatter ([] (float v) { return signedValue (v, 1) + " dB"; });
    for (const auto field : { SatField::low, SatField::mid, SatField::high, SatField::presence })
        knobs[(size_t) field]->setFormatter ([] (float v) { return signedValue (v, 1); });

    bypass = std::make_unique<PillButton> ("Bypass");
    bypass->setClickingTogglesState (true);
    bypass->attachTo (controller.parameter (shownBand, SatField::bypass));
    bypass->setTooltip (text ("Bypass\nLa banda suena sin procesar. Se guarda y se puede automatizar."));
    addAndMakeVisible (*bypass);

    solo.setOn (controller.isSoloed (shownBand));
    resized();
    repaint();
}

void SatPanel::openStyleMenu (std::optional<juce::Rectangle<int>> anchor)
{
    if (menuLayer != nullptr)
        return;
    menuAnchor = anchor;
    menuLayer = std::make_unique<MenuLayer> (*this);
    menuLayer->menu.setSelected (controller.getBand (controller.getSelectedBand()).style);
    addAndMakeVisible (*menuLayer);
    styleButton->setOpen (! anchor.has_value());
    resized();
    menuLayer->menu.grabKeyboardFocus();
}

void SatPanel::closeStyleMenu()
{
    if (menuLayer == nullptr)
        return;
    styleButton->setOpen (false);
    menuLayer->setVisible (false);
    // Called from the menu's own callbacks: delete it afterwards.
    juce::MessageManager::callAsync ([layer = std::shared_ptr<MenuLayer> (menuLayer.release())] () mutable { layer.reset(); });
    repaint();
}

AddSourceMenu* SatPanel::getAddSourceMenu() noexcept { return addMenuLayer != nullptr ? &addMenuLayer->menu : nullptr; }

void SatPanel::openAddSourceMenu()
{
    if (addMenuLayer != nullptr)
        return;
    const auto& m = processor.getSatModulation().get();
    auto followers = 0, generators = 0;
    for (int s = 0; s < sat::mod::maxSources; ++s)
        if (m.sourceExists (s))
            (sat::mod::isFollower (s) ? followers : generators)++;

    addMenuLayer = std::make_unique<AddMenuLayer> (*this);
    addMenuLayer->menu.setAvailable (followers < sat::mod::maxFollowers, generators < sat::mod::maxGenerators);
    addAndMakeVisible (*addMenuLayer);
    resized();
    addMenuLayer->menu.grabKeyboardFocus();
}

void SatPanel::closeAddSourceMenu()
{
    if (addMenuLayer == nullptr)
        return;
    addMenuLayer->setVisible (false);
    // Called from the menu's own callbacks: delete it afterwards.
    juce::MessageManager::callAsync ([layer = std::shared_ptr<AddMenuLayer> (addMenuLayer.release())] () mutable { layer.reset(); });
}

int SatPanel::addSource (bool generator)
{
    auto source = -1;
    processor.getSatModulation().edit ([&] (sat::mod::Settings& m) { source = m.addSource (generator); });
    modulationRow.refresh();
    if (source >= 0)
        openSourceEditor (source);
    return source;
}

void SatPanel::openSourceEditor (int source)
{
    if (! processor.getSatModulation().get().sourceExists (source))
        return;
    closeSourceEditor();
    sourceEditor = std::make_unique<SourceEditor> (processor, source, [this] { return controller.getNumBands(); });
    sourceEditor->onClose = [this] { closeSourceEditor(); };
    addAndMakeVisible (*sourceEditor);
    if (menuLayer != nullptr)
        menuLayer->toFront (false);
    modulationRow.setSelectedSource (source);
    resized();
}

void SatPanel::closeSourceEditor()
{
    if (sourceEditor == nullptr)
        return;
    modulationRow.setSelectedSource (-1);
    sourceEditor->setVisible (false);
    // Maybe called from the editor's own × button: delete it afterwards. It stops listening now.
    if (processor.getSaturationListenSource() == sourceEditor->getSource())
        processor.setSaturationListenSource (-1);
    juce::MessageManager::callAsync ([e = std::shared_ptr<SourceEditor> (sourceEditor.release())] () mutable { e.reset(); });
}

void SatPanel::refresh()
{
    if (controller.getSelectedBand() != shownBand)
        rebuildBandControls();

    const auto band = controller.getBand (shownBand);
    const auto styleName = param::satStyleNames()[(int) band.style];
    if (styleButton->getButtonText() != styleName)
        styleButton->setButtonText (styleName);

    solo.setOn (controller.isSoloed (shownBand));
    addBand.setEnabled (controller.canAddBand());
    display.refresh();

    modulationRow.refresh();
    if (sourceEditor != nullptr)
    {
        if (processor.getSatModulation().get().sourceExists (sourceEditor->getSource()))
            sourceEditor->refresh();
        else
            closeSourceEditor(); // removed from its chip
    }

    if (const auto s = subtitle(); s != shownSubtitle)
    {
        shownSubtitle = s;
        repaint (headerArea);
        repaint (card);
    }
}

void SatPanel::paint (juce::Graphics& g)
{
    const auto& theme = themeOf (*this);
    const auto& c = theme.colours;
    g.fillAll (c.background);

    // Header: colour, title, band count and labels.
    auto header = headerArea;
    g.setColour (theme.moduleColour (ModuleId::saturation));
    g.fillRoundedRectangle (juce::Rectangle<float> (10.0f, 10.0f).withCentre ({ (float) header.getX() + 5.0f, (float) header.getCentreY() }), 3.0f);
    header.removeFromLeft (20);
    const auto title = text ("Saturaci\xc3\xb3n multibanda");
    const auto titleFont = theme.display (16.0f);
    g.setColour (c.text);
    g.setFont (titleFont);
    g.drawText (title, header.removeFromLeft ((int) std::ceil (textWidth (titleFont, title))), juce::Justification::centredLeft, false);
    header.removeFromLeft (10);
    g.setColour (c.textMuted);
    g.setFont (theme.ui (12.0f));
    g.drawText (subtitle(), header.withRight (oversamplingLabel.getX() - 8), juce::Justification::centredLeft, true);
    g.setFont (theme.label());
    g.drawText ("OVERSAMPLING", oversamplingLabel, juce::Justification::centredRight, false);

    // Band card.
    const auto cardBounds = card.toFloat().reduced (0.5f);
    g.setColour (c.panelRaised);
    g.fillRoundedRectangle (cardBounds, theme.metrics.radiusCard);
    g.setColour (c.border);
    g.drawRoundedRectangle (cardBounds, theme.metrics.radiusCard, 1.0f);
    g.setColour (c.textMuted);
    g.setFont (theme.label());
    g.drawText ("BANDA " + juce::String (shownBand + 1) + text (" \xc2\xb7 ESTILO"), styleLabel, juce::Justification::centredLeft, false);
    g.drawText ("TONO DE LA BANDA", toneLabel, juce::Justification::centredLeft, false);
    g.setColour (c.border);
    g.fillRect (toneSeparator);
}

void SatPanel::resized()
{
    const auto& theme = themeOf (*this);
    auto area = getLocalBounds().reduced (16, 12);
    headerArea = area.removeFromTop (28);

    {
        auto row = headerArea;
        const auto aw = addBand.getPreferredBounds().getWidth() + 12;
        addBand.setBounds (row.removeFromRight (aw).withSizeKeepingCentre (aw, 28));
        row.removeFromRight (14);

        const auto labelWidth = [&] (const char* s) { return (int) std::ceil (textWidth (theme.label(), s)) + 4; };
        const auto ow = oversampling.getPreferredBounds().getWidth();
        oversampling.setBounds (row.removeFromRight (ow).withSizeKeepingCentre (ow, 25));
        row.removeFromRight (8);
        oversamplingLabel = row.removeFromRight (labelWidth ("OVERSAMPLING"));
    }

    area.removeFromTop (8);
    display.setBounds (area.removeFromTop (displayHeight));

    area.removeFromTop (8);
    const auto* driveKnob = knobs[(size_t) SatField::drive].get();
    const auto knobHeight = driveKnob != nullptr ? driveKnob->getPreferredBounds().getHeight() : 73;
    card = area.removeFromTop (10 + knobHeight + 8 + 1 + 8 + 32 + 10);

    auto inside = card.reduced (14, 10);
    auto row = inside.removeFromTop (knobHeight);

    auto styleColumn = row.removeFromLeft (150);
    styleLabel = styleColumn.withHeight (14).withY (row.getCentreY() - 22);
    styleButton->setBounds (styleColumn.withHeight (28).withY (styleLabel.getBottom() + 6));
    row.removeFromLeft (10);

    auto buttons = row.removeFromRight (76);
    solo.setBounds (buttons.withHeight (28).withY (row.getCentreY() - 31));
    if (bypass != nullptr)
        bypass->setBounds (buttons.withHeight (28).withY (row.getCentreY() + 3));
    row.removeFromRight (10);

    // The six knobs share the row, each centred in its slot.
    const std::array<SatField, 6> mainFields { SatField::drive, SatField::mix, SatField::feedback,
                                               SatField::feedbackFrequency, SatField::dynamics, SatField::level };
    const auto slotWidth = (float) row.getWidth() / (float) mainFields.size();
    for (size_t i = 0; i < mainFields.size(); ++i)
        if (auto* knob = knobs[(size_t) mainFields[i]].get())
        {
            const auto w = knob->getPreferredBounds().getWidth();
            const auto centreX = row.getX() + (int) std::round (slotWidth * ((float) i + 0.5f));
            knob->setBounds (juce::Rectangle<int> (w, row.getHeight()).withCentre ({ centreX, row.getCentreY() }));
        }

    inside.removeFromTop (8);
    toneSeparator = inside.removeFromTop (1);
    inside.removeFromTop (8);
    auto toneRow = inside.removeFromTop (32);
    toneLabel = toneRow.removeFromLeft (150);
    toneRow.removeFromLeft (10);
    for (const auto field : { SatField::low, SatField::mid, SatField::high, SatField::presence })
        if (auto* knob = knobs[(size_t) field].get())
        {
            const auto w = juce::jmax (110, knob->getPreferredBounds().getWidth());
            knob->setBounds (toneRow.removeFromLeft (w));
            toneRow.removeFromLeft (10);
        }

    area.removeFromTop (8);
    modulationRow.setBounds (area.removeFromTop (modulationRowHeight));

    if (sourceEditor != nullptr)
    {
        // Over the display, as in designs 08-02 and 08-03.
        const auto position = display.getPosition() + juce::Point<int> (86, 2);
        const auto x = juce::jmin (position.x, juce::jmax (0, getWidth() - 4 - SourceEditor::width));
        sourceEditor->setBounds (x, position.y, SourceEditor::width, SourceEditor::height);
    }

    if (addMenuLayer != nullptr)
    {
        addMenuLayer->setBounds (getLocalBounds());
        const auto button = modulationRow.getAddButton().getBounds() + modulationRow.getPosition();
        const auto x = juce::jmax (4, juce::jmin (button.getX(), getWidth() - 16 - AddSourceMenu::width));
        const auto y = juce::jmax (4, button.getY() - 6 - AddSourceMenu::menuHeight);
        addMenuLayer->menu.setBounds (x, y, AddSourceMenu::width, AddSourceMenu::menuHeight);
    }

    if (menuLayer != nullptr)
    {
        menuLayer->setBounds (getLocalBounds());
        const auto size = menuLayer->menu.getPreferredBounds();
        const auto bounds = getLocalBounds().reduced (4);
        int y = 0;
        auto x = 0;
        if (menuAnchor.has_value())
        {
            // From the mini panel: below its button, or above it if it does not fit.
            x = menuAnchor->getX();
            y = menuAnchor->getBottom() + 4;
            if (y + size.getHeight() > bounds.getBottom())
                y = menuAnchor->getY() - 4 - size.getHeight();
        }
        else
        {
            // From the card: above the button, as in the design; below it if it does not fit.
            const auto button = styleButton->getBounds();
            x = button.getX();
            y = button.getY() - 4 - size.getHeight();
            if (y < bounds.getY())
                y = button.getBottom() + 4;
        }
        x = juce::jlimit (bounds.getX(), juce::jmax (bounds.getX(), bounds.getRight() - size.getWidth()), x);
        y = juce::jlimit (bounds.getY(), juce::jmax (bounds.getY(), bounds.getBottom() - size.getHeight()), y);
        menuLayer->menu.setBounds (size.withPosition (x, y));
    }
}

} // namespace pm::ui
