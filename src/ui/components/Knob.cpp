// SPDX-License-Identifier: AGPL-3.0-or-later
// Copyright (C) 2026 JoseFrMunoz
// This file is part of P.Melodies. See LICENSE for the full license text.

#include "ui/components/Knob.h"

#include "core/ValueFormat.h"
#include "ui/theme/LookAndFeel.h"

namespace pm::ui
{

namespace
{
// Arc geometry from the design (44 × 44 viewBox): 270° sweep starting at 7:30.
constexpr float startAngle = juce::MathConstants<float>::pi * 1.25f;
constexpr float sweepAngle = juce::MathConstants<float>::pi * 1.5f;

constexpr int standardDial = 40;
constexpr int compactDial = 32;
constexpr int inlineDial = 30;
constexpr int modulationDotsRoom = 14; // beside the label of a standard knob
constexpr float modulationDotStep = 8.0f;
constexpr int valueHeight = 14;
constexpr int labelHeight = 12;
} // namespace

//==============================================================================
class Knob::ValueBubble final : public juce::Component
{
public:
    ValueBubble() { setInterceptsMouseClicks (false, false); }

    void setText (const juce::String& newText, const Theme& theme)
    {
        text = newText;
        font = theme.mono (11.0f);
        colours = { theme.colours.accent, theme.colours.onAccent };
        setSize ((int) std::ceil (textWidth (font, text)) + 14, 18);
        repaint();
    }

    void paint (juce::Graphics& g) override
    {
        g.setColour (colours.first);
        g.fillRoundedRectangle (getLocalBounds().toFloat(), 4.0f);
        g.setColour (colours.second);
        g.setFont (font);
        g.drawText (text, getLocalBounds(), juce::Justification::centred, false);
    }

private:
    juce::String text;
    juce::Font font { juce::FontOptions {} };
    std::pair<juce::Colour, juce::Colour> colours;
};

//==============================================================================
Knob::Knob (juce::RangedAudioParameter& p, juce::String labelText, Style knobStyle)
    : parameter (&p),
      attachment (std::make_unique<juce::ParameterAttachment> (p, [this] (float) { repaint(); }, nullptr)),
      label (std::move (labelText)),
      style (knobStyle)
{
    setTitle (label.isNotEmpty() ? label : p.getName (64));
    setRepaintsOnMouseActivity (false);
    attachment->sendInitialUpdate();
}

Knob::Knob (Value value, juce::String labelText, Style knobStyle)
    : plain (std::move (value)),
      label (std::move (labelText)),
      style (knobStyle)
{
    jassert (plain.get != nullptr && plain.set != nullptr);
    setTitle (label);
    setRepaintsOnMouseActivity (false);
    shownValue = plain.get();
}

void Knob::refresh()
{
    if (parameter != nullptr)
        return; // the attachment repaints
    const auto value = plain.get();
    if (! juce::exactlyEqual (value, shownValue))
    {
        shownValue = value;
        repaint();
    }
}

float Knob::getValue() const
{
    return parameter != nullptr ? parameter->convertFrom0to1 (parameter->getValue()) : plain.get();
}

float Knob::getNormalisedValue() const
{
    return parameter != nullptr ? parameter->getValue() : plain.range.convertTo0to1 (plain.range.snapToLegalValue (plain.get()));
}

const juce::NormalisableRange<float>& Knob::getRange() const noexcept
{
    return parameter != nullptr ? parameter->getNormalisableRange() : plain.range;
}

void Knob::beginGesture()
{
    if (attachment != nullptr)
        attachment->beginGesture();
}

void Knob::endGesture()
{
    if (attachment != nullptr)
        attachment->endGesture();
    else
        plain.set (plain.get(), true);
}

void Knob::setValueAsPartOfGesture (float value)
{
    if (attachment != nullptr)
        attachment->setValueAsPartOfGesture (value);
    else
    {
        plain.set (plain.range.snapToLegalValue (value), false);
        refresh();
    }
}

void Knob::setValueAsCompleteGesture (float value)
{
    if (attachment != nullptr)
        attachment->setValueAsCompleteGesture (value);
    else
    {
        plain.set (plain.range.snapToLegalValue (value), true);
        refresh();
    }
}

float Knob::valueForText (const juce::String& text) const
{
    if (parameter != nullptr)
        return parameter->convertFrom0to1 (parameter->getValueForText (text));
    if (plain.fromText)
        return plain.fromText (text);
    // Default: the number in the text ("12,5 ms" → 12.5), clamped to the range.
    return plain.range.snapToLegalValue (text.replaceCharacter (',', '.').retainCharacters ("0123456789.-").getFloatValue());
}

Knob::~Knob()
{
    hideBubble();
}

void Knob::setAccentColour (juce::Colour colour)
{
    accent = colour;
    repaint();
}

void Knob::setFormatter (Formatter newFormatter)
{
    formatter = std::move (newFormatter);
    repaint();
}

juce::String Knob::getValueText() const
{
    const auto value = getValue();

    if (formatter)
        return formatter (value);

    if (parameter == nullptr)
        return plain.toText ? plain.toText (value) : juce::String (value);

    auto text = parameter->getCurrentValueAsText();
    if (text.startsWithChar ('-'))
        text = format::unicodeMinus() + text.substring (1);

    const auto unit = parameter->getLabel();
    return unit.isNotEmpty() ? text + " " + unit : text;
}

juce::Rectangle<int> Knob::getPreferredBounds() const
{
    if (style == Style::compact)
        return { compactDial, compactDial };

    if (style == Style::valueOnly)
        return { (int) std::ceil (textWidth (themeOf (*this).mono (11.0f), getValueText())) + 8, 18 };

    if (style == Style::inlineRow)
    {
        const auto labelWidth = (int) std::ceil (textWidth (themeOf (*this).label(), label.toUpperCase()));
        return { inlineDial + 6 + juce::jmax (60, labelWidth + 4), inlineDial + 2 };
    }

    const auto& theme = themeOf (*this);
    const auto labelWidth = (int) std::ceil (textWidth (theme.label(), label.toUpperCase()));
    // Room for the modulation dots on both sides, so the label stays centred.
    return { juce::jmax (60, labelWidth + 4 + (modulatable ? 2 * modulationDotsRoom : 0)), standardDial + 4 + valueHeight + 3 + labelHeight };
}

void Knob::setModulation (const Modulation& newModulation)
{
    if (newModulation == modulation)
        return;
    modulation = newModulation;
    repaint();
}

juce::Rectangle<float> Knob::getModulationDotsArea() const
{
    const auto& theme = themeOf (*this);
    const auto labelWidth = textWidth (theme.label(), label.toUpperCase());
    const auto width = (float) juce::jmax (1, modulation.numDots) * modulationDotStep;
    if (style == Style::inlineRow)
    {
        const auto top = (float) (getHeight() / 2 - (labelHeight + valueHeight + 2) / 2);
        return { (float) (inlineDial + 6) + labelWidth + 4.0f, top, width, (float) labelHeight };
    }
    const auto labelTop = (float) (standardDial + 4 + valueHeight + 3);
    const auto left = (float) getWidth() * 0.5f + labelWidth * 0.5f + 3.0f;
    return { left, labelTop, juce::jmin (width, (float) getWidth() - left), (float) labelHeight };
}

void Knob::paintModulation (juce::Graphics& g, juce::Point<float> centre, float ringRadius, float ringWidth, float value)
{
    if (modulation.now >= 0.0f && std::abs (modulation.now - value) > 0.002f)
    {
        const auto from = startAngle + sweepAngle * value;
        const auto to = startAngle + sweepAngle * juce::jlimit (0.0f, 1.0f, modulation.now);
        juce::Path ring;
        ring.addCentredArc (centre.x, centre.y, ringRadius, ringRadius, 0.0f, juce::jmin (from, to), juce::jmax (from, to), true);
        g.setColour (modulation.ring.withAlpha (0.35f));
        g.strokePath (ring, juce::PathStrokeType (ringWidth + 2.0f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
        g.setColour (modulation.ring);
        g.strokePath (ring, juce::PathStrokeType (ringWidth, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
        g.fillEllipse (juce::Rectangle<float> (ringWidth * 2.4f, ringWidth * 2.4f).withCentre (centre.getPointOnCircumference (ringRadius, to)));
    }

    if (modulation.connected)
    {
        const auto area = getModulationDotsArea();
        // Closer together when the label leaves little room.
        const auto step = juce::jlimit (3.0f, modulationDotStep, (area.getWidth() - 5.4f) / (float) juce::jmax (1, modulation.numDots - 1));
        for (int i = 0; i < modulation.numDots; ++i)
        {
            g.setColour (modulation.dots[(size_t) i]);
            const auto x = area.getX() + 2.7f + step * (float) i;
            g.fillEllipse (juce::Rectangle<float> (5.4f, 5.4f).withCentre ({ x, area.getCentreY() }));
        }
    }
}

float Knob::valueAfterDrag (float startValue, float deltaPixels, bool fine) noexcept
{
    const auto delta = deltaPixels / pixelsForFullRange * (fine ? fineFactor : 1.0f);
    return juce::jlimit (0.0f, 1.0f, startValue + delta);
}

juce::Rectangle<float> Knob::getDialBounds() const
{
    const auto bounds = getLocalBounds().toFloat();
    if (style == Style::inlineRow)
        return { 0.0f, bounds.getCentreY() - (float) inlineDial * 0.5f, (float) inlineDial, (float) inlineDial };

    const auto size = (float) (style == Style::compact ? compactDial : standardDial);
    return { bounds.getCentreX() - size * 0.5f, style == Style::compact ? bounds.getCentreY() - size * 0.5f : 0.0f,
             size, size };
}

//==============================================================================
void Knob::paint (juce::Graphics& g)
{
    const auto& theme = themeOf (*this);
    const auto& c = theme.colours;
    const auto dial = getDialBounds();
    const auto scale = dial.getWidth() / 44.0f;
    const auto centre = dial.getCentre();
    const auto arcColour = accent.isTransparent() ? c.accent : accent;
    if (style == Style::valueOnly)
    {
        if (! isTyping())
        {
            g.setColour (dragging || hovering ? arcColour : c.text);
            g.setFont (theme.mono (11.0f));
            g.drawText (getValueText(), getLocalBounds(), valueJustification, false);
        }
        return;
    }

    const auto trackColour = hovering && ! dragging ? c.borderHover : c.border;
    const auto capColour = hovering && ! dragging ? c.knobCapHover : c.elevatedHigh;
    const auto capOutline = dragging ? arcColour : hovering ? c.knobCapBorderHover : c.borderStrong;
    const auto pointerColour = hovering && ! dragging ? c.textBright : c.text;

    const auto strokeWidth = (style == Style::standard ? 3.5f : 4.0f) * scale;
    const auto radius = 17.0f * scale;
    const juce::PathStrokeType stroke (strokeWidth, juce::PathStrokeType::curved, juce::PathStrokeType::rounded);

    juce::Path track;
    track.addCentredArc (centre.x, centre.y, radius, radius, 0.0f, startAngle, startAngle + sweepAngle, true);
    g.setColour (trackColour);
    g.strokePath (track, stroke);

    const auto value = getNormalisedValue();
    const auto valueAngle = startAngle + sweepAngle * value;

    if (value > 0.0005f)
    {
        juce::Path arc;
        arc.addCentredArc (centre.x, centre.y, radius, radius, 0.0f, startAngle, valueAngle, true);
        g.setColour (arcColour);
        g.strokePath (arc, stroke);
    }

    if (style == Style::compact)
    {
        const auto capRadius = 11.0f * scale;
        g.setColour (capColour);
        g.fillEllipse (juce::Rectangle<float> (capRadius * 2.0f, capRadius * 2.0f).withCentre (centre));
        return;
    }

    const auto capRadius = 11.5f * scale;
    const auto cap = juce::Rectangle<float> (capRadius * 2.0f, capRadius * 2.0f).withCentre (centre);
    g.setColour (capColour);
    g.fillEllipse (cap);
    g.setColour (capOutline);
    g.drawEllipse (cap, 1.0f);

    const auto pointerLength = 9.0f * scale;
    const auto tip = centre.getPointOnCircumference (pointerLength, valueAngle);
    g.setColour (pointerColour);
    g.drawLine ({ centre, tip }, 2.0f * scale);
    g.fillEllipse (juce::Rectangle<float> (2.0f * scale, 2.0f * scale).withCentre (centre));
    g.fillEllipse (juce::Rectangle<float> (2.0f * scale, 2.0f * scale).withCentre (tip));

    if (style == Style::inlineRow)
        paintModulation (g, centre, dial.getWidth() * 0.5f - 1.0f, 1.6f, value);
    else
        paintModulation (g, centre, dial.getWidth() * 0.5f - 1.0f, 2.0f, value);

    if (style == Style::inlineRow)
    {
        // Label over the value, to the right of the dial.
        auto text = getLocalBounds().withTrimmedLeft (inlineDial + 6);
        const auto top = text.getCentreY() - (labelHeight + valueHeight + 2) / 2;
        g.setColour (c.textMuted);
        g.setFont (theme.label());
        g.drawText (label.toUpperCase(), text.withY (top).withHeight (labelHeight), juce::Justification::centredLeft, false);
        if (! isTyping())
        {
            g.setColour (c.text);
            g.setFont (theme.mono (11.0f));
            g.drawText (getValueText(), text.withY (top + labelHeight + 2).withHeight (valueHeight),
                        juce::Justification::centredLeft, false);
        }
        return;
    }

    // Value and label underneath.
    auto text = getLocalBounds().withTrimmedTop (standardDial + 4);
    auto valueArea = text.removeFromTop (valueHeight);
    text.removeFromTop (3);

    if (! isTyping())
    {
        g.setColour (c.text);
        g.setFont (theme.mono (11.0f));
        g.drawText (getValueText(), valueArea, juce::Justification::centred, false);
    }

    g.setColour (c.textMuted);
    g.setFont (theme.label());
    g.drawText (label.toUpperCase(), text.removeFromTop (labelHeight), juce::Justification::centred, false);
}

void Knob::resized()
{
    if (editor != nullptr && style == Style::valueOnly)
        editor->setBounds (getLocalBounds());
    else if (editor != nullptr && style == Style::inlineRow)
        editor->setBounds (juce::Rectangle<int> (inlineDial + 6, getHeight() / 2 - 2, 54, 18));
    else if (editor != nullptr)
        editor->setBounds (juce::Rectangle<int> (54, 18).withCentre ({ getWidth() / 2, standardDial + 4 + valueHeight / 2 }));
}

//==============================================================================
void Knob::mouseEnter (const juce::MouseEvent&)
{
    hovering = true;
    repaint();
}

void Knob::mouseExit (const juce::MouseEvent&)
{
    hovering = false;
    repaint();
}

void Knob::mouseDown (const juce::MouseEvent& e)
{
    if (! isEnabled())
        return;

    if (e.mods.isPopupMenu() && onPopupMenu != nullptr)
    {
        onPopupMenu (e);
        return;
    }

    if (modulation.connected && onModulationClicked != nullptr && getModulationDotsArea().expanded (4.0f).contains (e.position))
    {
        onModulationClicked();
        return;
    }

    if (e.mods.isAltDown())
    {
        beginTyping();
        return;
    }

    if (isTyping())
        finishTyping (true);

    dragging = true;
    lastDragY = e.position.y;
    dragValue = getNormalisedValue();
    beginGesture();
    showBubble();
    repaint();
}

void Knob::mouseDrag (const juce::MouseEvent& e)
{
    if (! dragging)
        return;

    const auto delta = lastDragY - e.position.y;
    lastDragY = e.position.y;
    dragValue = valueAfterDrag (dragValue, delta, e.mods.isCtrlDown() || e.mods.isCommandDown());
    setNormalisedValueAsPartOfGesture (dragValue);
    showBubble();
}

void Knob::mouseUp (const juce::MouseEvent&)
{
    if (! dragging)
        return;

    dragging = false;
    endGesture();
    hideBubble();
    repaint();
}

void Knob::mouseDoubleClick (const juce::MouseEvent& e)
{
    if (! isEnabled() || e.mods.isAltDown())
        return;
    if (doubleClickTypes)
        beginTyping();
    else
        resetToDefault();
}

void Knob::mouseWheelMove (const juce::MouseEvent& e, const juce::MouseWheelDetails& wheel)
{
    if (! isEnabled() || isTyping())
        return;

    const auto direction = (wheel.deltaY >= 0.0f) != wheel.isReversed ? 1.0f : -1.0f;
    if (std::abs (wheel.deltaY) < 1.0e-4f)
        return;

    const auto fine = e.mods.isCtrlDown() || e.mods.isCommandDown();
    const auto step = wheelStep * (fine ? fineFactor : 1.0f) * direction;

    const auto& range = getRange();
    const auto current = range.convertFrom0to1 (getNormalisedValue());
    auto target = range.convertFrom0to1 (juce::jlimit (0.0f, 1.0f, getNormalisedValue() + step));

    // Always move at least one step of the parameter, even with very fine wheels.
    if (range.interval > 0.0f && std::abs (target - current) < range.interval * 0.5f)
        target = juce::jlimit (range.start, range.end, current + range.interval * direction);

    setValueAsCompleteGesture (target);
}

//==============================================================================
void Knob::setNormalisedValueAsPartOfGesture (float normalised)
{
    setValueAsPartOfGesture (getRange().convertFrom0to1 (normalised));
}

void Knob::setNormalisedValueAsCompleteGesture (float normalised)
{
    setValueAsCompleteGesture (getRange().convertFrom0to1 (normalised));
}

void Knob::resetToDefault()
{
    if (parameter != nullptr)
        setNormalisedValueAsCompleteGesture (parameter->getDefaultValue());
    else
        setValueAsCompleteGesture (plain.defaultValue);
}

void Knob::showBubble()
{
    if (style != Style::standard)
        return; // the value is already visible next to the control

    juce::Component* host = nullptr;
    for (auto* parent = getParentComponent(); parent != nullptr && host == nullptr; parent = parent->getParentComponent())
        if (parent->getProperties().contains (overlayHostProperty))
            host = parent;
    if (host == nullptr)
        host = findParentComponentOfClass<juce::AudioProcessorEditor>();
    if (host == nullptr)
        host = dynamic_cast<juce::AudioProcessorEditor*> (getTopLevelComponent());
    if (host == nullptr)
        return;

    if (bubble == nullptr)
    {
        bubble = std::make_unique<ValueBubble>();
        host->addAndMakeVisible (*bubble);
    }

    bubble->setText (getValueText(), themeOf (*this));
    const auto dial = getDialBounds();
    const auto anchor = host->getLocalPoint (this, juce::Point<float> (dial.getCentreX(), dial.getY() - 8.0f));
    bubble->setTopLeftPosition (juce::roundToInt (anchor.x - bubble->getWidth() * 0.5f), juce::roundToInt (anchor.y) - bubble->getHeight());
    bubble->toFront (false);
}

void Knob::hideBubble()
{
    if (bubble != nullptr)
    {
        if (auto* parent = bubble->getParentComponent())
            parent->removeChildComponent (bubble.get());
        bubble.reset();
    }
}

//==============================================================================
void Knob::beginTyping()
{
    if (style == Style::compact || isTyping())
        return;

    const auto& theme = themeOf (*this);
    editor = std::make_unique<juce::TextEditor>();
    editor->setFont (theme.mono (11.0f));
    editor->setJustification (juce::Justification::centred);
    editor->setIndents (2, 1);
    editor->setText (parameter != nullptr ? parameter->getCurrentValueAsText() : getValueText(), false);
    if (style == Style::valueOnly)
        editor->setJustification (valueJustification);
    editor->setTitle (getTitle());
    editor->onReturnKey = [this] { finishTyping (true); };
    editor->onEscapeKey = [this] { finishTyping (false); };
    editor->onFocusLost = [this] { finishTyping (true); };
    addAndMakeVisible (*editor);
    resized();
    editor->grabKeyboardFocus();
    editor->selectAll();
    repaint();
}

void Knob::finishTyping (bool apply)
{
    if (editor == nullptr)
        return;

    if (apply)
    {
        const auto text = editor->getText().trim();
        if (text.isNotEmpty())
            setValueAsCompleteGesture (valueForText (text));
    }

    // The editor may be calling us from one of its own callbacks: delete it afterwards.
    auto* finished = editor.release();
    finished->onReturnKey = nullptr;
    finished->onEscapeKey = nullptr;
    finished->onFocusLost = nullptr;
    finished->setVisible (false);
    juce::MessageManager::callAsync ([finished] { delete finished; });
    repaint();
}

//==============================================================================
std::unique_ptr<juce::AccessibilityHandler> Knob::createAccessibilityHandler()
{
    struct ValueInterface final : public juce::AccessibilityRangedNumericValueInterface
    {
        explicit ValueInterface (Knob& k) : knob (k) {}

        bool isReadOnly() const override { return false; }
        double getCurrentValue() const override { return knob.getValue(); }
        void setValue (double newValue) override { knob.setValueAsCompleteGesture ((float) newValue); }

        AccessibleValueRange getRange() const override
        {
            const auto& r = knob.getRange();
            return { { r.start, r.end }, r.interval };
        }

        Knob& knob;
    };

    return std::make_unique<juce::AccessibilityHandler> (
        *this, juce::AccessibilityRole::slider, juce::AccessibilityActions(),
        juce::AccessibilityHandler::Interfaces { std::make_unique<ValueInterface> (*this) });
}

} // namespace pm::ui
