// SPDX-License-Identifier: AGPL-3.0-or-later
// Copyright (C) 2026 JoseFrMunoz
// This file is part of P.Melodies. See LICENSE for the full license text.

#pragma once

#include <juce_audio_processors/juce_audio_processors.h>

#include <array>
#include <functional>
#include <memory>

namespace pm::ui
{

/**
    Rotary control bound to a plugin parameter, or to a plain value that is not one (the
    saturation's modulation, which lives in the state: §12) (docs/design/html/06, "Knob · estados").

    - Drag up/down: adjusts the value (full range in 200 px). With Ctrl: ten times finer.
    - Double click: back to the default value.
    - Alt + click: type the value. Enter applies, Esc cancels.
    - Wheel: small steps (finer with Ctrl).
    - While dragging, a bubble above the knob shows the value.
    - States: normal, hover, dragging, typing.

    Each drag is a single gesture for the host (and, in phase 5, a single undo step).
*/
class Knob final : public juce::Component, public juce::SettableTooltipClient
{
public:
    enum class Style
    {
        standard, // 46 px dial with pointer, value and label underneath
        compact,  // 32 px dial without pointer (footer); text is drawn by the parent
        valueOnly, // just the value text, with the same interactions (settings panel)
        inlineRow  // 30 px dial with pointer, label and value to its right (saturation tone)
    };

    using Formatter = std::function<juce::String (float value)>;

    /** A value that is not a plugin parameter: its range, default and where it is read and written. */
    struct Value
    {
        juce::NormalisableRange<float> range;
        float defaultValue = 0.0f;
        std::function<float()> get;                         // real value
        std::function<void (float value, bool complete)> set; // complete: last change of a gesture
        Formatter toText;                                   // "10 ms"; also the typed text
        std::function<float (const juce::String&)> fromText; // typed text → value (optional)
    };

    Knob (juce::RangedAudioParameter& parameter, juce::String labelText, Style style = Style::standard);
    Knob (Value value, juce::String labelText, Style style = Style::standard);
    ~Knob() override;

    /** For plain values: repaints when the value changed elsewhere (call it from a timer). */
    void refresh();

    /** Double click types the value instead of resetting it (as the saturation's mini panel). */
    void setDoubleClickTypes (bool shouldType) noexcept { doubleClickTypes = shouldType; }

    /** Where the valueOnly style puts its text (right by default). */
    void setValueJustification (juce::Justification justification) noexcept { valueJustification = justification; }

    /**
        What modulates the knob (the saturation, §12): a ring outside the dial from the knob's value
        to where the modulation takes it now, and one dot per kind of source after the label.
    */
    struct Modulation
    {
        bool connected = false; // some connection reaches the knob: the dots are drawn
        float now = -1.0f;      // normalised value it is taken to now; −1 while nothing runs
        juce::Colour ring;      // colour of the ring: its first source
        std::array<juce::Colour, 2> dots {};
        int numDots = 0;

        bool operator== (const Modulation&) const = default;
    };

    /** A knob that can be modulated leaves room for the dots beside its label. */
    void setModulatable (bool canBeModulated) noexcept { modulatable = canBeModulated; }

    void setModulation (const Modulation& newModulation);
    const Modulation& getModulation() const noexcept { return modulation; }

    /** Right click (only with this set: without it, a right click drags as usual). */
    std::function<void (const juce::MouseEvent&)> onPopupMenu;

    /** Click on the modulation dots (only while connected). */
    std::function<void()> onModulationClicked;

    /** Where the modulation dots are (local), and the centre of the dial. */
    juce::Rectangle<float> getModulationDotsArea() const;
    juce::Point<float> getDialCentre() const { return getDialBounds().getCentre(); }

    void setAccentColour (juce::Colour colour);
    juce::Colour getAccentColour() const noexcept { return accent; }
    void setFormatter (Formatter newFormatter);

    /** Current value formatted for display ("−1,5 dB"). */
    juce::String getValueText() const;

    /** The parameter of a parameter knob (not to be called on a plain value knob). */
    juce::RangedAudioParameter& getParameter() const noexcept
    {
        jassert (parameter != nullptr);
        return *parameter;
    }

    bool isParameter() const noexcept { return parameter != nullptr; }

    /** Current value in its units. */
    float getValue() const;

    /** Preferred size for the style. */
    juce::Rectangle<int> getPreferredBounds() const;

    // Interaction helpers, public so they can be unit tested without synthesising mouse events.
    static constexpr float pixelsForFullRange = 200.0f;
    static constexpr float fineFactor = 0.1f;
    static constexpr float wheelStep = 0.01f;

    /** Normalised value after dragging `deltaPixels` upwards from `startValue`. */
    static float valueAfterDrag (float startValue, float deltaPixels, bool fine) noexcept;

    void resetToDefault();
    void beginTyping();
    bool isTyping() const noexcept { return editor != nullptr; }
    bool isDragging() const noexcept { return dragging; }

    // Component
    void paint (juce::Graphics&) override;
    void resized() override;
    void mouseEnter (const juce::MouseEvent&) override;
    void mouseExit (const juce::MouseEvent&) override;
    void mouseDown (const juce::MouseEvent&) override;
    void mouseDrag (const juce::MouseEvent&) override;
    void mouseUp (const juce::MouseEvent&) override;
    void mouseDoubleClick (const juce::MouseEvent&) override;
    void mouseWheelMove (const juce::MouseEvent&, const juce::MouseWheelDetails&) override;
    void lookAndFeelChanged() override { repaint(); }
    void enablementChanged() override { setAlpha (isEnabled() ? 1.0f : 0.4f); }
    std::unique_ptr<juce::AccessibilityHandler> createAccessibilityHandler() override;

private:
    class ValueBubble;

    float getNormalisedValue() const;
    const juce::NormalisableRange<float>& getRange() const noexcept;
    void beginGesture();
    void endGesture();
    void setValueAsPartOfGesture (float value);
    void setValueAsCompleteGesture (float value);
    float valueForText (const juce::String& text) const;
    void setNormalisedValueAsPartOfGesture (float normalised);
    void setNormalisedValueAsCompleteGesture (float normalised);
    juce::Rectangle<float> getDialBounds() const;
    void paintModulation (juce::Graphics&, juce::Point<float> centre, float ringRadius, float ringWidth, float value);
    void showBubble();
    void hideBubble();
    void finishTyping (bool apply);

    juce::RangedAudioParameter* parameter = nullptr;
    std::unique_ptr<juce::ParameterAttachment> attachment;
    Value plain;          // a plain value knob (parameter == nullptr)
    float shownValue = 0.0f;
    bool doubleClickTypes = false;
    Modulation modulation;
    bool modulatable = false;
    juce::Justification valueJustification = juce::Justification::centredRight;
    const juce::String label;
    const Style style;
    juce::Colour accent;
    Formatter formatter;

    bool hovering = false;
    bool dragging = false;
    float lastDragY = 0.0f;
    float dragValue = 0.0f;

    std::unique_ptr<juce::TextEditor> editor;
    std::unique_ptr<ValueBubble> bubble;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (Knob)
};

} // namespace pm::ui
