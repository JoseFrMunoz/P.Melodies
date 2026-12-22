// SPDX-License-Identifier: AGPL-3.0-or-later
// Copyright (C) 2026 JoseFrMunoz
// This file is part of P.Melodies. See LICENSE for the full license text.

#include "ui/sat/SatPanel.h"

#include "PluginProcessor.h"
#include "ui/ModuleInfo.h"
#include "core/SatModulationStore.h"
#include "core/ValueFormat.h"
#include "ui/Icons.h"
#include "ui/sat/ModulationTargets.h"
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

/**
    While a chip is dragged to connect it (design 08-04): the page dims except where it can be
    dropped, the targets are outlined, a line follows the pointer and snaps to the nearest target.
    The mouse stays with the chip: this layer only draws.
*/
class SatPanel::ConnectLayer final : public juce::Component
{
public:
    ConnectLayer (SatPanel& p, int s) : source (s), panel (p)
    {
        setInterceptsMouseClicks (false, false);
        pointer = panel.modulationRow.getDotPosition (source) + panel.modulationRow.getPosition().toFloat();
    }

    void move (juce::Point<float> position)
    {
        pointer = position;
        const auto t = panel.connectTargetAt (position);
        snapped = t.has_value() ? std::optional<sat::mod::Target> (t->target) : std::nullopt;
        snappedToBand = t.has_value() && t->shape == ConnectTarget::Shape::band;
        repaint();
    }

    const int source;
    std::optional<sat::mod::Target> snapped;
    bool snappedToBand = false;

    void paint (juce::Graphics& g) override
    {
        const auto& theme = themeOf (*this);
        const auto colour = theme.modulationColour (source);
        const auto targets = panel.getConnectTargets();

        // Dim everything but the display, the knobs and the chip being dragged.
        juce::Path dim;
        dim.setUsingNonZeroWinding (false);
        dim.addRectangle (getLocalBounds().toFloat());
        dim.addRoundedRectangle (panel.display.getBounds().toFloat(), 8.0f);
        for (const auto& t : targets)
            if (t.shape == ConnectTarget::Shape::round)
                dim.addRoundedRectangle (panel.anchorOf (t.target).toFloat().expanded (6.0f), 10.0f);
        if (auto* chip = panel.modulationRow.findChip (source))
            dim.addRoundedRectangle ((chip->getBounds() + panel.modulationRow.getPosition()).toFloat(), 8.0f);
        g.setColour (theme.colours.backdrop.withMultipliedAlpha (0.92f)); // about 55 % black in "Oscuro"
        g.fillPath (dim);

        const float dashes[] = { 3.0f, 3.0f };
        juce::Rectangle<float> snappedArea;
        for (const auto& t : targets)
        {
            const auto hot = snapped.has_value() && *snapped == t.target;
            if (hot)
                snappedArea = t.area;
            juce::Path outline;
            if (t.shape == ConnectTarget::Shape::round)
                outline.addEllipse (t.area);
            else if (t.shape == ConnectTarget::Shape::button)
                outline.addRoundedRectangle (t.area, 5.0f);
            else
                outline.addRoundedRectangle (t.area, 6.0f);

            if (hot)
            {
                g.setColour (colour.withAlpha (0.35f));
                g.strokePath (outline, juce::PathStrokeType (5.0f));
                g.setColour (colour);
                g.strokePath (outline, juce::PathStrokeType (2.2f));
            }
            else
            {
                juce::Path dashed;
                juce::PathStrokeType (1.0f).createDashedStroke (dashed, outline, dashes, 2);
                g.setColour (colour.withAlpha (t.shape == ConnectTarget::Shape::band ? 0.35f : 0.5f));
                g.fillPath (dashed);
            }
        }

        // The connection: from the chip's dot to the target (or the pointer).
        const auto from = panel.modulationRow.getDotPosition (source) + panel.modulationRow.getPosition().toFloat();
        const auto to = snapped.has_value() && ! snappedToBand && ! snappedArea.isEmpty() ? snappedArea.getCentre() : pointer;
        g.setColour (colour.withAlpha (0.35f));
        g.drawLine ({ from, to }, 5.0f);
        g.setColour (colour);
        g.drawLine ({ from, to }, 2.0f);
        g.fillEllipse (juce::Rectangle<float> (11.0f, 11.0f).withCentre (from));
        g.fillEllipse (juce::Rectangle<float> (8.0f, 8.0f).withCentre (to));

        // What it would connect.
        if (snapped.has_value())
        {
            const auto label = modview::sourceName (source) + juce::String (juce::CharPointer_UTF8 (" \xe2\x86\x92 "))
                               + modtarget::targetName (panel.processor.getSatModulation().get(), *snapped);
            const auto font = theme.ui (11.5f);
            const auto w = std::ceil (textWidth (font, label)) + 16.0f;
            auto box = juce::Rectangle<float> (w, 22.0f).withPosition (to.x + 18.0f, to.y - 36.0f);
            box = box.withX (juce::jlimit (4.0f, (float) getWidth() - 4.0f - w, box.getX())).withY (juce::jmax (4.0f, box.getY()));
            g.setColour (theme.colours.elevatedHigh);
            g.fillRoundedRectangle (box, 5.0f);
            g.setColour (theme.colours.borderHover);
            g.drawRoundedRectangle (box, 5.0f, 1.0f);
            g.setColour (theme.colours.text);
            g.setFont (font);
            g.drawText (label, box, juce::Justification::centred, false);
        }
    }

private:
    SatPanel& panel;
    juce::Point<float> pointer;
};

/** Holds the connections of a destination; a click outside closes it. */
class SatPanel::SlotLayer final : public juce::Component
{
public:
    SlotLayer (SatPanel& p, const sat::mod::Target& target)
        : panel (p), slots (p.processor.getSatModulation(), p.processor.getSaturationMonitor(), target)
    {
        setTitle ("Conexiones");
        addAndMakeVisible (slots);
    }

    void mouseDown (const juce::MouseEvent&) override { panel.closeSlotPanel(); }

    SatPanel& panel;
    SlotPanel slots;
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

    modulationRow.onConnectStarted = [this] (int source) { beginConnect (source); };
    modulationRow.onConnectMoved = [this] (int, juce::Point<float> where) { moveConnect (where + modulationRow.getPosition().toFloat()); };
    modulationRow.onConnectEnded = [this] (int, juce::Point<float> where) { endConnect (where + modulationRow.getPosition().toFloat()); };

    display.onCrossoverPopupMenu = [this] (int crossover)
    { showTargetMenu (sat::mod::Target::forCrossover (crossover), display); };
    display.onCrossoverModulationClicked = [this] (int crossover) { openSlotPanel (sat::mod::Target::forCrossover (crossover)); };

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
    if (slotLayer != nullptr && slotLayer->slots.getTarget().kind == sat::mod::TargetKind::band)
        closeSlotPanel(); // its knob is going
    shownBand = controller.getSelectedBand();
    const auto copper = themeOf (*this).moduleColour (ModuleId::saturation);

    for (const auto& spec : knobSpecs)
    {
        auto& knob = knobs[(size_t) spec.field];
        knob = std::make_unique<Knob> (controller.parameter (shownBand, spec.field), text (spec.label),
                                       spec.tone ? Knob::Style::inlineRow : Knob::Style::standard);
        knob->setAccentColour (copper);
        knob->setTooltip (text (spec.help) + text ("\nClic derecho: modularlo."));
        knob->setModulatable (true);
        if (const auto target = modtarget::bandTargetOf (spec.field))
        {
            const auto t = sat::mod::Target::forBand (shownBand, *target);
            auto* k = knob.get();
            knob->onPopupMenu = [this, t, k] (const juce::MouseEvent&) { showTargetMenu (t, *k); };
            knob->onModulationClicked = [this, t] { openSlotPanel (t); };
        }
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

//==============================================================================
std::vector<SatPanel::ConnectTarget> SatPanel::getConnectTargets() const
{
    std::vector<ConnectTarget> targets;
    for (const auto& spec : knobSpecs)
        if (auto* knob = knobs[(size_t) spec.field].get())
            if (const auto field = modtarget::bandTargetOf (spec.field))
            {
                const auto centre = knob->getDialCentre() + knob->getPosition().toFloat();
                const auto radius = spec.tone ? 18.0f : 25.0f;
                targets.push_back ({ sat::mod::Target::forBand (shownBand, *field),
                                     juce::Rectangle<float> (2.0f * radius, 2.0f * radius).withCentre (centre), ConnectTarget::Shape::round });
            }

    const auto origin = display.getPosition().toFloat();
    for (int j = 0; j < controller.getNumBands() - 1; ++j)
        targets.push_back ({ sat::mod::Target::forCrossover (j), display.slopeButton (j).expanded (4.0f) + origin,
                             ConnectTarget::Shape::button });
    // A band column of the display: its drive (dragging up and down in it is drive too).
    for (int b = 0; b < controller.getNumBands(); ++b)
        targets.push_back ({ sat::mod::Target::forBand (b, sat::mod::BandTarget::drive), display.bandArea (b).reduced (4.0f) + origin,
                             ConnectTarget::Shape::band });
    return targets;
}

std::optional<SatPanel::ConnectTarget> SatPanel::connectTargetAt (juce::Point<float> position) const
{
    std::optional<ConnectTarget> best;
    auto bestDistance = 1.0e9f;
    for (const auto& t : getConnectTargets())
    {
        if (t.shape == ConnectTarget::Shape::band)
            continue;
        // Knobs and crossover buttons snap from a little around them.
        const auto reach = t.shape == ConnectTarget::Shape::round ? t.area.getWidth() * 0.5f + 12.0f : 0.0f;
        const auto distance = t.shape == ConnectTarget::Shape::round ? t.area.getCentre().getDistanceFrom (position)
                                                                     : (t.area.expanded (10.0f).contains (position) ? 0.0f : 1.0e9f);
        if (distance <= reach && distance < bestDistance)
        {
            bestDistance = distance;
            best = t;
        }
    }
    if (best.has_value())
        return best;
    for (const auto& t : getConnectTargets())
        if (t.shape == ConnectTarget::Shape::band && t.area.contains (position))
            return t;
    return std::nullopt;
}

juce::Rectangle<int> SatPanel::anchorOf (const sat::mod::Target& target) const
{
    if (target.kind == sat::mod::TargetKind::band && target.band == shownBand)
        if (auto* knob = knobs[(size_t) modtarget::fieldOf ((sat::mod::BandTarget) target.field)].get())
        {
            const auto centre = (knob->getDialCentre() + knob->getPosition().toFloat()).roundToInt();
            return juce::Rectangle<int> (44, 44).withCentre (centre);
        }
    if (target.kind == sat::mod::TargetKind::band)
        return display.bandArea (target.band).toNearestInt().withHeight (40) + display.getPosition();
    if (target.kind == sat::mod::TargetKind::crossover && target.index < controller.getNumBands() - 1)
        return display.slopeButton (target.index).toNearestInt() + display.getPosition();
    return {};
}

void SatPanel::beginConnect (int source)
{
    closeSlotPanel();
    closeAddSourceMenu();
    if (sourceEditor != nullptr)
        sourceEditor->setVisible (false); // over the display's targets; back when the drag ends
    connectLayer = std::make_unique<ConnectLayer> (*this, source);
    addAndMakeVisible (*connectLayer);
    connectLayer->setBounds (getLocalBounds());
}

void SatPanel::moveConnect (juce::Point<float> position)
{
    if (connectLayer != nullptr)
        connectLayer->move (position);
}

bool SatPanel::endConnect (juce::Point<float> position)
{
    if (connectLayer == nullptr)
        return false;
    const auto source = connectLayer->source;
    connectLayer.reset();
    if (sourceEditor != nullptr)
        sourceEditor->setVisible (true);

    const auto target = connectTargetAt (position);
    if (! target.has_value())
        return false;
    auto slot = -1;
    processor.getSatModulation().edit ([&] (sat::mod::Settings& m) { slot = m.connect (source, target->target); });
    refresh();
    if (slot < 0)
        return false;
    openSlotPanel (target->target);
    return true;
}

SlotPanel* SatPanel::getSlotPanel() noexcept { return slotLayer != nullptr ? &slotLayer->slots : nullptr; }

void SatPanel::openSlotPanel (const sat::mod::Target& target)
{
    closeSlotPanel();
    if (modtarget::slotsReaching (processor.getSatModulation().get(), target).empty())
        return;
    slotLayer = std::make_unique<SlotLayer> (*this, target);
    addAndMakeVisible (*slotLayer);
    resized();
}

void SatPanel::closeSlotPanel()
{
    if (slotLayer == nullptr)
        return;
    slotLayer->setVisible (false);
    // Maybe called from inside the panel: delete it afterwards.
    juce::MessageManager::callAsync ([layer = std::shared_ptr<SlotLayer> (slotLayer.release())] () mutable { layer.reset(); });
}

juce::PopupMenu SatPanel::buildTargetMenu (const sat::mod::Target& target) const
{
    const auto& m = processor.getSatModulation().get();
    const auto name = target.kind == sat::mod::TargetKind::band ? modtarget::fieldName ((sat::mod::BandTarget) target.field)
                                                                 : modtarget::targetName (m, target);
    return modtarget::buildMenu (m, target, name, themeOf (*this));
}

void SatPanel::handleTargetMenuResult (const sat::mod::Target& target, int result)
{
    if (result == 0)
        return;
    modtarget::applyMenuResult (processor.getSatModulation(), target, result);
    refresh();
}

void SatPanel::showTargetMenu (const sat::mod::Target& target, juce::Component& anchor)
{
    buildTargetMenu (target).showMenuAsync (juce::PopupMenu::Options().withTargetComponent (&anchor).withMousePosition(),
                                            [safe = juce::Component::SafePointer<SatPanel> (this), target] (int result)
                                            {
                                                if (safe != nullptr)
                                                    safe->handleTargetMenuResult (target, result);
                                            });
}

void SatPanel::refreshModulationViews()
{
    const auto& m = processor.getSatModulation().get();
    const auto& monitor = processor.getSaturationMonitor();
    const auto& theme = themeOf (*this);

    for (const auto& spec : knobSpecs)
        if (auto* knob = knobs[(size_t) spec.field].get())
            if (const auto field = modtarget::bandTargetOf (spec.field))
                knob->setModulation (modtarget::knobModulation (m, monitor, sat::mod::Target::forBand (shownBand, *field), theme));

    SatDisplay::Modulation view;
    const auto octaves = std::log2 (dsp::sat::maxCrossoverHz / dsp::sat::minCrossoverHz);
    const auto hzOf = [octaves] (float unit) { return dsp::sat::minCrossoverHz * std::exp2 ((double) unit * octaves); };
    const auto crossovers = controller.getCrossovers();
    for (int j = 0; j < controller.getNumBands() - 1; ++j)
    {
        const auto target = sat::mod::Target::forCrossover (j);
        const auto k = modtarget::knobModulation (m, monitor, target, theme);
        if (! k.connected)
            continue;
        const auto knob = (float) (std::log2 (crossovers[(size_t) j] / dsp::sat::minCrossoverHz) / octaves);
        const auto range = modtarget::modulationRange (m, target, knob);
        view.crossoverConnected[(size_t) j] = true;
        view.crossoverLowHz[(size_t) j] = hzOf (range.low);
        view.crossoverHighHz[(size_t) j] = hzOf (range.high);
        view.crossoverNowHz[(size_t) j] = k.now >= 0.0f ? hzOf (k.now) : 0.0;
        view.crossoverColour[(size_t) j] = k.numDots > 0 ? (k.ring.isTransparent() ? k.dots[0] : k.ring) : theme.colours.modFollower;
    }
    for (int b = 0; b < controller.getNumBands(); ++b)
    {
        const auto k = modtarget::knobModulation (m, monitor, sat::mod::Target::forBand (b, sat::mod::BandTarget::level), theme);
        if (! k.connected)
            continue;
        view.levelConnected[(size_t) b] = true;
        view.levelNowDb[(size_t) b] = k.now >= 0.0f ? (k.now * 2.0f - 1.0f) * sat::maxLevelDb : -1000.0f;
        view.levelColour[(size_t) b] = k.ring.isTransparent() ? k.dots[0] : k.ring;
    }
    display.setModulation (view);

    if (slotLayer != nullptr)
    {
        slotLayer->slots.refresh();
        if (slotLayer->slots.isEmpty())
            closeSlotPanel();
        else if (slotLayer->slots.getHeight() != slotLayer->slots.getPreferredHeight())
            resized();
    }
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
    refreshModulationViews();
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

void SatPanel::lookAndFeelChanged()
{
    const auto copper = themeOf (*this).moduleColour (ModuleId::saturation);
    for (auto& knob : knobs)
        if (knob != nullptr)
            knob->setAccentColour (copper);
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
    header.removeFromLeft (10 + infoButtonSpace); // the "i" of the module (ModulePanel)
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
            const auto w = juce::jmin (knob->getPreferredBounds().getWidth(), (int) slotWidth - 2);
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

    if (connectLayer != nullptr)
        connectLayer->setBounds (getLocalBounds());

    if (slotLayer != nullptr)
    {
        slotLayer->setBounds (getLocalBounds());
        const auto anchor = anchorOf (slotLayer->slots.getTarget());
        const auto h = slotLayer->slots.getPreferredHeight();
        const auto w = SlotPanel::width;
        auto y = anchor.getY() - 6 - h;
        if (y < 4)
            y = anchor.getBottom() + 6;
        y = juce::jlimit (4, juce::jmax (4, getHeight() - 4 - h), y);
        const auto x = juce::jlimit (4, juce::jmax (4, getWidth() - 4 - w), anchor.getCentreX() - w / 2);
        slotLayer->slots.setBounds (x, y, w, h);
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
