// SPDX-License-Identifier: AGPL-3.0-or-later
// Copyright (C) 2026 JoseFrMunoz
// This file is part of P.Melodies. See LICENSE for the full license text.

#include "ui/sat/SatBandPopup.h"

#include "core/ValueFormat.h"
#include "ui/Icons.h"
#include "ui/sat/SatDisplay.h"
#include "ui/theme/LookAndFeel.h"

namespace pm::ui
{

namespace
{
using param::SatField;

juce::String text (const char* utf8) { return juce::String (juce::CharPointer_UTF8 (utf8)); }

constexpr int padding = 5;
constexpr int rowHeight = 22;
constexpr int valuesTop = padding + rowHeight + 4; // separator line
constexpr int lineHeight = 15;
constexpr int shadowMargin = 10;
constexpr int editorWidth = 76;

void dontTakeFocus (juce::Component& c)
{
    // The panel never takes the keyboard: the space bar must keep reaching FL Studio.
    c.setWantsKeyboardFocus (false);
    c.setMouseClickGrabsKeyboardFocus (false);
}

juce::String levelValue (float db)
{
    return (db > 0.05f ? "+" : "") + format::number (db, 1, true) + " dB";
}
} // namespace

//==============================================================================
/** Number and style of the band, with a chevron: opens the grid of styles. */
class SatBandPopup::StyleButton final : public juce::Button
{
public:
    StyleButton() : juce::Button ("Estilo de la banda") { dontTakeFocus (*this); }

    void set (int newNumber, const juce::String& newName, juce::Colour newColour, bool isBypassed)
    {
        if (newNumber != number || newName != name || newColour != colour || isBypassed != bypassed)
        {
            number = newNumber;
            name = newName;
            colour = newColour;
            bypassed = isBypassed;
            setTitle ("Estilo de la banda " + juce::String (number) + ": " + name);
            repaint();
        }
    }

    int preferredWidth (const Theme& theme) const
    {
        return 3 + 16 + 6 + (int) std::ceil (textWidth (theme.ui (11.5f, Weight::semiBold), name)) + 4 + 18;
    }

    void paintButton (juce::Graphics& g, bool isMouseOver, bool) override
    {
        const auto& theme = themeOf (*this);
        const auto& c = theme.colours;
        auto r = getLocalBounds().toFloat().reduced (0.5f);
        g.setColour (isMouseOver ? c.elevatedHigh : c.background);
        g.fillRoundedRectangle (r, 6.0f);
        g.setColour (isMouseOver ? colour : c.border);
        g.drawRoundedRectangle (r, 6.0f, 1.0f);

        const auto alpha = bypassed ? 0.45f : 1.0f;
        auto area = getLocalBounds().toFloat().withTrimmedLeft (3.0f);
        const auto badge = area.removeFromLeft (16.0f).withSizeKeepingCentre (16.0f, 16.0f);
        g.setColour ((bypassed ? c.textDim : colour).withMultipliedAlpha (alpha));
        g.fillEllipse (badge);
        g.setColour (c.onAccent);
        g.setFont (theme.ui (9.5f, Weight::semiBold));
        g.drawText (juce::String (number), badge, juce::Justification::centred, false);
        area.removeFromLeft (6.0f);
        const auto chevron = area.removeFromRight (18.0f);
        g.setColour (colour.interpolatedWith (c.text, 0.5f).withMultipliedAlpha (alpha));
        g.setFont (theme.ui (11.5f, Weight::semiBold));
        g.drawText (name, area, juce::Justification::centredLeft, false);
        icons::draw (g, icons::Icon::chevronDown, chevron.withTrimmedRight (6.0f), 12.0f, c.textMuted, 1.4f);
    }

private:
    int number = 1;
    juce::String name;
    juce::Colour colour;
    bool bypassed = false;
};

//==============================================================================
/** Headphones: a click toggles the band's solo, holding them is momentary (as the card's Solo). */
class SatBandPopup::SoloButton final : public HoldToggleButton
{
public:
    SoloButton() : HoldToggleButton ("Solo") { dontTakeFocus (*this); }

    void setAccent (juce::Colour newColour)
    {
        if (newColour != colour)
        {
            colour = newColour;
            repaint();
        }
    }

    void paintButton (juce::Graphics& g, bool isMouseOver, bool) override
    {
        const auto& theme = themeOf (*this);
        const auto& c = theme.colours;
        const auto r = getLocalBounds().toFloat().reduced (0.5f);
        const auto on = getToggleState();
        if (on)
        {
            g.setColour (colour);
            g.fillRoundedRectangle (r, 6.0f);
        }
        else if (isMouseOver)
        {
            g.setColour (c.elevatedHigh);
            g.fillRoundedRectangle (r, 6.0f);
            g.setColour (c.border);
            g.drawRoundedRectangle (r, 6.0f, 1.0f);
        }
        icons::draw (g, icons::Icon::headphones, getLocalBounds().toFloat(), 14.0f, on ? c.onAccent : c.textSecondary, 1.4f);
    }

private:
    juce::Colour colour;
};

//==============================================================================
/** Follows the pointer over the panel and all its controls. */
class SatBandPopup::HoverTracker final : public juce::MouseListener
{
public:
    explicit HoverTracker (SatBandPopup& p) : popup (p) {}

    void mouseEnter (const juce::MouseEvent& e) override { popup.setHovered (true, inParent (e)); }
    void mouseExit (const juce::MouseEvent& e) override { popup.setHovered (false, inParent (e)); }

private:
    juce::Point<float> inParent (const juce::MouseEvent& e) const
    {
        return e.getEventRelativeTo (&popup).position + popup.getPosition().toFloat();
    }

    SatBandPopup& popup;
};

//==============================================================================
SatBandPopup::SatBandPopup (SatDisplay& d, SatController& c)
    : display (d),
      controller (c),
      style (std::make_unique<StyleButton>()),
      solo (std::make_unique<SoloButton>()),
      bypass ("Bypass de la banda", icons::Icon::power, 14.0f),
      remove ("Eliminar banda", icons::Icon::close, 13.0f)
{
    setTitle ("Banda");
    setInterceptsMouseClicks (true, true);

    style->setTooltip (text ("Estilo de la banda\nAbre la rejilla de estilos. Con drive a 0 ning\xc3\xban estilo cambia el "
                             "sonido; su car\xc3\xa1" "cter crece con el drive."));
    style->onClick = [this]
    {
        if (band < 0)
            return;
        controller.setSelectedBand (band);
        if (onStyleClicked)
            onStyleClicked (style->getBounds().translated (getX(), getY()));
    };

    solo->setTooltip (text ("Solo\nEscucha solo esta banda (puede haber varias en solo). Un clic lo deja activado; mantenerlo "
                            "pulsado lo activa solo mientras lo pulsas. No se guarda."));
    solo->onChange = [this] (bool on)
    {
        if (band >= 0)
            controller.setSoloed (band, on);
        if (onBandsChanged)
            onBandsChanged (false);
    };

    bypass.setTooltip (text ("Bypass de la banda\nLa banda suena sin procesar. Se guarda y se puede automatizar."));
    bypass.onClick = [this]
    {
        if (band >= 0)
            controller.setValue (band, SatField::bypass, bypassed ? 0.0f : 1.0f);
        refreshContent();
        if (onBandsChanged)
            onBandsChanged (false);
    };

    remove.setTooltip (text ("Eliminar banda\nLa banda de al lado ocupa su sitio. Tambi\xc3\xa9n con la tecla Supr."));
    remove.onClick = [this]
    {
        if (band < 0 || ! controller.canRemoveBand())
            return;
        controller.removeBand (band);
        // The bands move: the display chooses again from where the pointer is.
        hovered = false;
        if (onBandsChanged)
            onBandsChanged (true);
    };

    for (auto* comp : std::initializer_list<juce::Component*> { style.get(), solo.get(), &bypass, &remove })
    {
        dontTakeFocus (*comp);
        addAndMakeVisible (comp);
    }
    setVisible (false);

    hoverTracker = std::make_unique<HoverTracker> (*this);
    addMouseListener (hoverTracker.get(), true);
}

SatBandPopup::~SatBandPopup()
{
    removeMouseListener (hoverTracker.get());
}

juce::Button& SatBandPopup::getStyleButton() noexcept { return *style; }
HoldToggleButton& SatBandPopup::getSoloButton() noexcept { return *solo; }

void SatBandPopup::setHovered (bool isOver, juce::Point<float> positionInParent)
{
    // Moving between the panel and one of its buttons is not leaving it.
    if (! isOver && isVisible())
    {
        const auto local = (positionInParent - getPosition().toFloat()).roundToInt();
        if (hitTest (local.x, local.y))
            return;
    }
    hovered = isOver;
    if (onHoverChanged)
        onHoverChanged (isOver, positionInParent);
}

void SatBandPopup::update (int newBand, juce::Rectangle<float> column, juce::Rectangle<int> area)
{
    if (newBand < 0)
    {
        band = -1;
        hovered = false;
        setVisible (false);
        return;
    }

    band = newBand;
    refreshContent();

    const auto cardWidth = (float) cardArea.getWidth();
    const auto left = (float) area.getX() + margin;
    cardX = juce::jlimit (left, juce::jmax (left, (float) area.getRight() - margin - cardWidth), column.getX() + margin);
    cardY = (float) area.getY() + margin;
    layout();
    setVisible (true);
}

void SatBandPopup::refreshContent()
{
    if (band < 0)
        return;

    const auto& theme = themeOf (*this);
    const auto& c = theme.colours;
    const auto copper = theme.moduleColour (ModuleId::saturation);
    const auto b = controller.getBand (band);

    const auto newDrive = "Drive " + format::number (b.driveDb, 1) + " dB";
    const auto newLevel = "Nivel " + levelValue (b.levelDb);
    if (newDrive != driveText || newLevel != levelText || b.bypassed != bypassed)
    {
        driveText = newDrive;
        levelText = newLevel;
        bypassed = b.bypassed;
        repaint();
    }

    style->set (band + 1, param::satStyleNames()[(int) b.style], copper, bypassed);
    solo->setAccent (copper);
    solo->setOn (controller.isSoloed (band));
    bypass.setIconColour (bypassed ? c.textDim : copper);
    bypass.setTitle (bypassed ? text ("Activar la banda") : text ("Bypass de la banda"));
    remove.setEnabled (controller.canRemoveBand());
    setTooltip ("Banda " + juce::String (band + 1)
                + text ("\nDoble clic en el drive o el nivel para escribirlos. La rueda cambia el drive."));

    const auto width = padding + style->preferredWidth (theme) + 4 + rowHeight + 2 + rowHeight + 12 + rowHeight + padding;
    cardArea.setSize (juce::jmax (minCardWidth, width), cardHeight);
}

void SatBandPopup::layout()
{
    if (band < 0)
        return;

    const auto cardW = cardArea.getWidth();
    const auto card = juce::Rectangle<float> (cardX, cardY, (float) cardW, (float) cardHeight);
    const auto bounds = card.getSmallestIntegerContainer().expanded (shadowMargin);
    setBounds (bounds);
    cardArea = card.translated (-(float) bounds.getX(), -(float) bounds.getY()).getSmallestIntegerContainer().withSize (cardW, cardHeight);

    // Name and style, solo and bypass to its right, × at the end.
    auto top = cardArea.reduced (padding, 0).withTrimmedTop (padding).withHeight (rowHeight);
    remove.setBounds (top.removeFromRight (rowHeight));
    style->setBounds (top.removeFromLeft (style->preferredWidth (themeOf (*this))));
    top.removeFromLeft (4);
    solo->setBounds (top.removeFromLeft (rowHeight));
    top.removeFromLeft (2);
    bypass.setBounds (top.removeFromLeft (rowHeight));

    if (editor != nullptr)
    {
        const auto value = valueArea (typedField);
        editor->setBounds (typedField == SatField::drive ? value.withWidth (editorWidth)
                                                         : value.withTrimmedLeft (value.getWidth() - editorWidth));
    }
}

juce::Rectangle<int> SatBandPopup::valueArea (SatField field) const
{
    auto line = cardArea.reduced (10, 0).withTrimmedTop (valuesTop + 3).withHeight (lineHeight);
    return field == SatField::level ? line.removeFromRight (line.getWidth() / 2) : line.removeFromLeft (line.getWidth() / 2);
}

bool SatBandPopup::hitTest (int x, int y)
{
    return cardArea.contains (x, y);
}

void SatBandPopup::paint (juce::Graphics& g)
{
    if (band < 0)
        return;

    const auto& theme = themeOf (*this);
    const auto& c = theme.colours;
    const auto card = cardArea.toFloat();

    juce::DropShadow (juce::Colours::black.withAlpha (0.5f), 14, { 0, 4 }).drawForRectangle (g, cardArea);
    g.setColour (c.elevated);
    g.fillRoundedRectangle (card.reduced (0.5f), 8.0f);
    g.setColour (c.borderStrong);
    g.drawRoundedRectangle (card.reduced (0.5f), 8.0f, 1.0f);

    g.setColour (c.border);
    g.fillRect (juce::Rectangle<float> (card.getX() + 8.0f, card.getY() + (float) valuesTop, card.getWidth() - 16.0f, 1.0f));

    const auto alpha = bypassed ? 0.45f : 1.0f;
    g.setFont (theme.mono (10.5f, Weight::regular));
    g.setColour (c.text.withMultipliedAlpha (alpha));
    if (! (isTyping() && typedField == SatField::drive))
        g.drawText (driveText, valueArea (SatField::drive), juce::Justification::centredLeft, false);
    if (! (isTyping() && typedField == SatField::level))
        g.drawText (levelText, valueArea (SatField::level), juce::Justification::centredRight, false);
}

void SatBandPopup::mouseDown (const juce::MouseEvent&)
{
    // A click on the card (not on its buttons) selects the band, as a click in its column.
    if (band >= 0)
        controller.setSelectedBand (band);
    if (onBandsChanged)
        onBandsChanged (false);
}

void SatBandPopup::mouseDoubleClick (const juce::MouseEvent& e)
{
    for (const auto field : { SatField::drive, SatField::level })
        if (valueArea (field).expanded (0, 3).contains (e.getPosition()))
            beginTyping (field);
}

void SatBandPopup::mouseWheelMove (const juce::MouseEvent& e, const juce::MouseWheelDetails& wheel)
{
    // The wheel over the panel works as over the band.
    display.wheel (band, wheel.isReversed ? -wheel.deltaY : wheel.deltaY, e.mods.isShiftDown());
    refreshContent();
    if (onBandsChanged)
        onBandsChanged (false);
}

//==============================================================================
void SatBandPopup::beginTyping (SatField field)
{
    if (band < 0 || (field != SatField::drive && field != SatField::level))
        return;
    if (editor != nullptr)
        finishTyping();

    typedField = field;
    editor = std::make_unique<juce::TextEditor>();
    auto& e = *editor;
    e.setTitle (field == SatField::drive ? "Drive de la banda" : "Nivel de la banda");
    e.setFont (themeOf (*this).mono (11.0f));
    e.setJustification (juce::Justification::centred);
    const auto value = controller.getBand (band);
    e.setText (format::number (field == SatField::drive ? value.driveDb : value.levelDb, 1, true), false);
    e.onReturnKey = [this] { finishTyping(); };
    e.onEscapeKey = [this]
    {
        // Esc leaves the value as it was: losing the focus when the editor goes must not apply it.
        if (editor != nullptr)
            editor->onFocusLost = nullptr;
        juce::MessageManager::callAsync ([safe = juce::Component::SafePointer<SatBandPopup> (this)]
                                         {
                                             if (safe != nullptr)
                                             {
                                                 safe->editor.reset();
                                                 safe->repaint();
                                             }
                                         });
    };
    e.onFocusLost = [this] { finishTyping(); };
    addAndMakeVisible (e);
    layout();
    e.grabKeyboardFocus();
    e.selectAll();
    repaint();
}

void SatBandPopup::applyTyped (SatField field, const juce::String& typed)
{
    if (band < 0 || ! typed.containsAnyOf ("0123456789"))
        return;
    const auto value = (float) format::parseNumber (typed);
    if (! std::isfinite (value))
        return;
    if (field == SatField::drive)
        controller.setValue (band, field, juce::jlimit (0.0f, sat::maxDriveDb, value));
    else if (field == SatField::level)
        controller.setValue (band, field, juce::jlimit (-sat::maxLevelDb, sat::maxLevelDb, value));
    refreshContent();
}

void SatBandPopup::finishTyping()
{
    if (editor == nullptr)
        return;
    applyTyped (typedField, editor->getText());

    // The editor may be calling us from one of its own callbacks: delete it afterwards.
    juce::MessageManager::callAsync ([safe = juce::Component::SafePointer<SatBandPopup> (this),
                                      old = std::shared_ptr<juce::TextEditor> (editor.release())] () mutable
                                     {
                                         old.reset();
                                         if (safe != nullptr)
                                             safe->repaint();
                                     });
    if (onBandsChanged)
        onBandsChanged (false);
}

} // namespace pm::ui
