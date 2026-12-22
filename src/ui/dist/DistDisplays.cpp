// SPDX-License-Identifier: AGPL-3.0-or-later
// Copyright (C) 2026 JoseFrMunoz
// This file is part of P.Melodies. See LICENSE for the full license text.

#include "ui/dist/DistDisplays.h"

#include "core/Parameters.h"
#include "ui/theme/LookAndFeel.h"

namespace pm::ui
{

namespace
{
juce::String text (const char* utf8) { return juce::String (juce::CharPointer_UTF8 (utf8)); }

/** Display frame: background, border, and the clip for what is drawn inside (as the compressor's). */
void drawFrame (juce::Graphics& g, const Theme& theme, juce::Rectangle<float> bounds)
{
    g.setColour (theme.colours.window);
    g.fillRoundedRectangle (bounds, theme.metrics.radiusCard);
    g.setColour (theme.colours.borderSubtle);
    g.drawRoundedRectangle (bounds.reduced (0.5f), theme.metrics.radiusCard, 1.0f);

    juce::Path clip;
    clip.addRoundedRectangle (bounds.reduced (1.0f), theme.metrics.radiusCard - 1.0f);
    g.reduceClipRegion (clip);
}

void strokeDashed (juce::Graphics& g, const juce::Path& path, float thickness, float dash, float space)
{
    const float pattern[] { dash, space };
    juce::Path dashed;
    juce::PathStrokeType (thickness).createDashedStroke (dashed, path, pattern, 2);
    g.fillPath (dashed);
}

juce::StringArray modeHelp()
{
    return {
        text ("Hard clip\nRecorta en seco lo que pasa de 0 dBFS. Con m\xc3\xa1s drive, la onda se vuelve cuadrada: "
              "agresivo y con pegada. Con drive 0 solo recorta los picos."),
        text ("Foldback\nLo que pasa del techo se dobla hacia dentro: agudos met\xc3\xa1licos y digitales que cambian "
              "mucho con el drive."),
        text ("Rectificador\nDa la vuelta a la parte negativa de la onda: suena una octava m\xc3\xa1s arriba, \xc3\xa1spero "
              "y con cuerpo. Act\xc3\xba" "a siempre, tambi\xc3\xa9n sin drive: dosif\xc3\xad" "calo con Mix."),
        text ("Fuzz\nSaturaci\xc3\xb3n fuerte y asim\xc3\xa9trica, como un pedal de transistor. Con mucho drive, casi "
              "cuadrada."),
        text ("Bitcrusher\nReduce los bits: por debajo de unos 10 se oye grano; con 1 a 4, ruido roto. El drive "
              "empuja la se\xc3\xb1" "al contra un recorte antes."),
        text ("Downsample\nBaja la frecuencia de muestreo: quita agudos y a\xc3\xb1" "ade tonos met\xc3\xa1licos que no "
              "estaban. El drive empuja la se\xc3\xb1" "al contra un recorte antes."),
    };
}
} // namespace

//==============================================================================
DistModeCards::DistModeCards() : names (param::distModeNames()), help (modeHelp())
{
    setTitle ("Modo");
    setWantsKeyboardFocus (false);
}

void DistModeCards::attachTo (juce::RangedAudioParameter& parameter)
{
    attachment.reset();
    attachment = std::make_unique<juce::ParameterAttachment> (
        parameter, [this] (float value) { setSelectedIndex (juce::roundToInt (value), juce::dontSendNotification); }, nullptr);
    attachment->sendInitialUpdate();
}

void DistModeCards::setSelectedIndex (int index, juce::NotificationType notification)
{
    index = juce::jlimit (0, dsp::dist::numModes - 1, index);
    if (index == selected)
        return;

    selected = index;
    repaint();
    if (notification != juce::dontSendNotification && attachment != nullptr)
        attachment->setValueAsCompleteGesture ((float) index);
}

void DistModeCards::setAccentColour (juce::Colour colour)
{
    accent = colour;
    repaint();
}

juce::Rectangle<float> DistModeCards::getCardBounds (int index) const
{
    const auto n = (float) dsp::dist::numModes;
    const auto w = ((float) getWidth() - gap * (n - 1.0f)) / n;
    return { (float) index * (w + gap), 0.0f, w, (float) getHeight() };
}

int DistModeCards::cardAt (juce::Point<float> position) const
{
    for (int i = 0; i < dsp::dist::numModes; ++i)
        if (getCardBounds (i).contains (position))
            return i;
    return -1;
}

juce::Path DistModeCards::iconOf (int mode)
{
    // Drawn for P.Melodies (docs/design/html/04-distorsion.html), in a 40 × 30 box.
    juce::Path p;
    switch ((dsp::dist::Mode) mode)
    {
        case dsp::dist::Mode::hardClip:
            p.startNewSubPath (2, 26); p.lineTo (12, 26); p.lineTo (28, 4); p.lineTo (38, 4);
            break;
        case dsp::dist::Mode::foldback:
            p.startNewSubPath (2, 26); p.lineTo (10, 6); p.lineTo (16, 20); p.lineTo (24, 10); p.lineTo (30, 24); p.lineTo (38, 4);
            break;
        case dsp::dist::Mode::rectifier:
            p.startNewSubPath (2, 4); p.lineTo (20, 26); p.lineTo (38, 4);
            break;
        case dsp::dist::Mode::fuzz:
            p.startNewSubPath (2, 26); p.cubicTo (10, 26, 12, 24, 16, 18); p.lineTo (24, 12); p.cubicTo (28, 6, 30, 4, 38, 4);
            break;
        case dsp::dist::Mode::bitcrusher:
            p.startNewSubPath (2, 26);
            for (int i = 0; i < 6; ++i)
            {
                p.lineTo (8.0f + 6.0f * (float) i, 26.0f - 4.0f * (float) i);
                p.lineTo (8.0f + 6.0f * (float) i, 22.0f - 4.0f * (float) i);
            }
            p.lineTo (38, 6);
            break;
        case dsp::dist::Mode::downsample:
        {
            const float ys[] { 15, 8, 5, 9, 17, 24, 22 };
            p.startNewSubPath (2, 15);
            for (int i = 0; i < 7; ++i)
            {
                const auto x = i < 6 ? 7.0f + 5.0f * (float) i : 38.0f;
                p.lineTo (x, ys[i]);
                if (i < 6)
                    p.lineTo (x, ys[i + 1]);
            }
            break;
        }
    }
    return p;
}

juce::String DistModeCards::getTooltip()
{
    if (juce::isPositiveAndBelow (hovered, help.size()))
        return help[hovered];
    return text ("Modo\nQu\xc3\xa9 le hace la distorsi\xc3\xb3n a la se\xc3\xb1" "al. Todos comparten drive, filtros, tono, mix y salida.");
}

void DistModeCards::paint (juce::Graphics& g)
{
    const auto& theme = themeOf (*this);
    const auto& c = theme.colours;
    const auto colour = accent.isTransparent() ? c.accent : accent;

    for (int i = 0; i < dsp::dist::numModes; ++i)
    {
        const auto card = getCardBounds (i).reduced (0.5f);
        const auto on = i == selected;
        const auto over = i == hovered;

        // Selected: a dark tint of the module colour with its outline (design 04).
        g.setColour (on ? c.panelRaised.overlaidWith (colour.withAlpha (0.16f)) : c.panelRaised);
        g.fillRoundedRectangle (card, theme.metrics.radiusCard);
        g.setColour (on ? colour : over ? c.borderHover : c.border);
        g.drawRoundedRectangle (card, theme.metrics.radiusCard, 1.0f);

        const auto ink = on ? theme.emphasised (colour, 0.35f) : over ? c.text : c.textSecondary;
        const auto content = card.withSizeKeepingCentre (card.getWidth(), 30.0f + 4.0f + 14.0f);
        auto icon = iconOf (i);
        icon.applyTransform (juce::AffineTransform::translation (content.getCentreX() - 20.0f, content.getY()));
        g.setColour (ink);
        g.strokePath (icon, juce::PathStrokeType (1.8f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));

        g.setFont (theme.ui (12.0f, Weight::medium));
        g.drawText (names[i], content.withTop (content.getBottom() - 14.0f), juce::Justification::centred, false);
    }
}

void DistModeCards::mouseMove (const juce::MouseEvent& e)
{
    if (const auto index = cardAt (e.position); index != hovered)
    {
        hovered = index;
        repaint();
    }
}

void DistModeCards::mouseExit (const juce::MouseEvent&)
{
    hovered = -1;
    repaint();
}

void DistModeCards::mouseDown (const juce::MouseEvent& e)
{
    if (const auto index = cardAt (e.position); index >= 0)
        setSelectedIndex (index);
}

std::unique_ptr<juce::AccessibilityHandler> DistModeCards::createAccessibilityHandler()
{
    struct ValueInterface final : public juce::AccessibilityTextValueInterface
    {
        explicit ValueInterface (DistModeCards& c) : cards (c) {}
        bool isReadOnly() const override { return false; }
        juce::String getCurrentValueAsString() const override { return cards.names[cards.selected]; }
        void setValueAsString (const juce::String& value) override
        {
            if (const auto index = cards.names.indexOf (value); index >= 0)
                cards.setSelectedIndex (index);
        }
        DistModeCards& cards;
    };

    return std::make_unique<juce::AccessibilityHandler> (
        *this, juce::AccessibilityRole::comboBox, juce::AccessibilityActions(),
        juce::AccessibilityHandler::Interfaces { std::make_unique<ValueInterface> (*this) });
}

//==============================================================================
DistCurveView::DistCurveView()
{
    setTitle ("Curva de transferencia");
    setTooltip (text ("Curva de transferencia\nMuestra de entrada (horizontal, de \xe2\x88\x92" "1 a +1 = 0 dBFS) frente a lo "
                      "que el modo hace con ella, con el drive aplicado (vertical). La l\xc3\xadnea discontinua es la "
                      "se\xc3\xb1" "al sin tocar. Sin el tono, el mix ni la salida."));
    setInterceptsMouseClicks (false, false);
}

void DistCurveView::setCurve (dsp::dist::Mode newMode, float driveDb, float bits)
{
    const auto newGain = juce::Decibels::decibelsToGain (juce::jlimit (0.0f, dsp::dist::maxDriveDb, driveDb));
    const auto newStep = dsp::dist::usesBits (newMode) ? dsp::dist::bitStep (bits) : 0.0f;
    if (newMode == mode && juce::exactlyEqual (newGain, gain) && juce::exactlyEqual (newStep, step))
        return;
    mode = newMode;
    gain = newGain;
    step = newStep;
    repaint();
}

void DistCurveView::setAccentColour (juce::Colour colour)
{
    accent = colour;
    repaint();
}

float DistCurveView::outputFor (float input) const noexcept
{
    return dsp::dist::shape (mode, input * gain, step);
}

juce::Rectangle<float> DistCurveView::plotArea() const noexcept
{
    auto area = getLocalBounds().toFloat().reduced (12.0f, 10.0f);
    area.removeFromTop (16.0f); // the caption
    return area;
}

juce::Point<float> DistCurveView::pointFor (float input) const noexcept
{
    const auto area = plotArea();
    const auto x = juce::jlimit (-1.0f, 1.0f, input);
    const auto y = juce::jlimit (-1.0f, 1.0f, outputFor (x));
    return { area.getCentreX() + 0.5f * x * area.getWidth(), area.getCentreY() - 0.5f * y * area.getHeight() };
}

juce::Path DistCurveView::makeCurvePath() const
{
    // Four points per pixel: the steps of the Bitcrusher stay sharp and the folds stay visible.
    const auto points = juce::jmax (64, (int) plotArea().getWidth() * 4);
    juce::Path path;
    path.startNewSubPath (pointFor (-1.0f));
    for (int i = 1; i <= points; ++i)
        path.lineTo (pointFor (-1.0f + 2.0f * (float) i / (float) points));
    return path;
}

juce::String DistCurveView::note() const
{
    return mode == dsp::dist::Mode::downsample ? text ("Act\xc3\xba" "a en el tiempo: mira la forma de onda") : juce::String();
}

void DistCurveView::paint (juce::Graphics& g)
{
    const auto& theme = themeOf (*this);
    const auto& c = theme.colours;
    const auto bounds = getLocalBounds().toFloat();
    const auto colour = accent.isTransparent() ? c.accent : accent;

    juce::Graphics::ScopedSaveState state (g);
    drawFrame (g, theme, bounds);
    const auto area = plotArea();

    g.setColour (c.grid);
    g.drawVerticalLine ((int) area.getCentreX(), bounds.getY(), bounds.getBottom());
    g.drawHorizontalLine ((int) area.getCentreY(), bounds.getX(), bounds.getRight());

    // The untouched signal.
    g.setColour (c.border);
    juce::Path identity;
    identity.startNewSubPath (area.getBottomLeft());
    identity.lineTo (area.getTopRight());
    strokeDashed (g, identity, 1.0f, 3.0f, 3.0f);

    g.setColour (colour);
    g.strokePath (makeCurvePath(), juce::PathStrokeType (2.2f, juce::PathStrokeType::mitered, juce::PathStrokeType::rounded));

    g.setColour (c.textMuted);
    g.setFont (theme.label());
    g.drawText ("CURVA DE TRANSFERENCIA", juce::Rectangle<float> (bounds.getX() + 10.0f, bounds.getY() + 8.0f, bounds.getWidth() - 20.0f, 14.0f),
                juce::Justification::centredLeft, true);

    // The note goes in the lower right quarter, which no curve of the clip crosses.
    if (const auto n = note(); n.isNotEmpty())
    {
        const auto box = area.withTrimmedLeft (0.5f * area.getWidth() + 6.0f).withTrimmedTop (0.5f * area.getHeight() + 6.0f);
        g.setColour (c.textSecondary);
        g.setFont (theme.ui (11.0f));
        g.drawFittedText (n, box.toNearestInt(), juce::Justification::bottomRight, 4, 1.0f);
    }
}

//==============================================================================
DistWaveView::DistWaveView()
{
    setTitle ("Forma de onda");
    setTooltip (text ("Forma de onda\nLa se\xc3\xb1" "al real, unos 20 ms: la entrada del m\xc3\xb3" "dulo en discontinua y su salida "
                      "en continua, con la misma escala. Empieza donde la entrada cruza el cero hacia arriba, as\xc3\xad que "
                      "un tono estable se queda quieto. Cuando la entrada calla, se congela."));
    setInterceptsMouseClicks (false, false);
}

void DistWaveView::setSampleRate (double rate)
{
    if (rate <= 0.0 || juce::exactlyEqual (rate, sampleRate))
        return;
    sampleRate = rate;
    windowSamples = juce::jmax (2, (int) std::round (windowSeconds * rate));
    // A quarter of a second: enough to find a rising crossing of tones down to about 5 Hz.
    history.assign ((size_t) juce::jmax (4 * windowSamples, (int) std::round (0.25 * rate)), {});
    clear();
}

void DistWaveView::clear()
{
    newest = -1;
    stored = 0;
    shownInput.clear();
    shownOutput.clear();
    triggered = false;
    scale = 1.0f;
    repaint();
}

void DistWaveView::setAccentColour (juce::Colour colour)
{
    accent = colour;
    repaint();
}

void DistWaveView::push (const dsp::dist::ScopeFrame* frames, int count)
{
    if (history.empty() || count <= 0)
        return;

    const auto size = (int) history.size();
    auto lastLoud = -1;
    for (int i = 0; i < count; ++i)
    {
        newest = (newest + 1) % size;
        history[(size_t) newest] = frames[i];
        if (std::abs (frames[i].input) >= silenceLevel)
            lastLoud = i;
    }
    stored = juce::jmin (size, stored + count);

    // Frozen on silence (answer 9): the picture ends at the last frame whose input has sound, so
    // silent frames never replace it, not even when a sound stops in the middle of these frames.
    // Without input there is nothing to trigger on; what the module still lets out then (the
    // tail of its DC blocker, for example) is not drawn.
    if (lastLoud >= 0)
    {
        const auto quietAge = count - 1 - lastLoud;
        if (stored >= quietAge + windowSamples)
            takePicture (quietAge);
    }
}

void DistWaveView::takePicture (int endAge)
{
    const auto size = (int) history.size();
    const auto at = [&] (int age) -> const dsp::dist::ScopeFrame& { return history[(size_t) ((newest - age + size) % size)]; };

    // Ages: 0 is the newest frame. The window may start at most `windowSamples − 1` frames
    // before `endAge`, so it ends there, and at least as far back as the history goes.
    const auto latestStart = endAge + windowSamples - 1;
    const auto oldest = stored - 1;

    // Hysteresis: a crossing counts only after the input has been below −5 % of its peak, so
    // noise around zero does not move the picture.
    auto peak = 0.0f;
    for (int age = oldest; age >= 0; --age)
        peak = juce::jmax (peak, std::abs (at (age).input));
    const auto threshold = 0.05f * peak;

    auto start = latestStart;
    triggered = false;
    auto armed = false;
    for (int age = oldest - 1; age >= latestStart; --age)
    {
        const auto x = at (age).input;
        if (x < -threshold)
            armed = true;
        else if (armed && x > 0.0f && at (age + 1).input <= 0.0f)
        {
            start = age;
            triggered = true;
            armed = false;
        }
    }
    // The last candidate is the newest crossing that still has a whole window after it.

    const auto first = shownInput.empty();
    shownInput.resize ((size_t) windowSamples);
    shownOutput.resize ((size_t) windowSamples);
    auto shownPeak = 0.0f;
    for (int i = 0; i < windowSamples; ++i)
    {
        const auto& f = at (start - i);
        shownInput[(size_t) i] = f.input;
        shownOutput[(size_t) i] = f.output;
        shownPeak = juce::jmax (shownPeak, std::abs (f.input), std::abs (f.output));
    }

    // Auto-zoom to the peak of both: out at once, in gently (the first picture, at once).
    const auto target = juce::jmax (silenceLevel * 10.0f, shownPeak * 1.1f);
    scale = target > scale || first ? target : scale + 0.25f * (target - scale);
    repaint();
}

juce::Path DistWaveView::makePath (const std::vector<float>& samples, juce::Rectangle<float> area) const
{
    juce::Path path;
    const auto n = (int) samples.size();
    if (n < 2)
        return path;
    const auto half = 0.5f * area.getHeight();
    const auto yOf = [&] (float v) { return area.getCentreY() - juce::jlimit (-1.0f, 1.0f, v / scale) * half; };
    path.startNewSubPath (area.getX(), yOf (samples[0]));
    for (int i = 1; i < n; ++i)
        path.lineTo (area.getX() + area.getWidth() * (float) i / (float) (n - 1), yOf (samples[(size_t) i]));
    return path;
}

void DistWaveView::paint (juce::Graphics& g)
{
    const auto& theme = themeOf (*this);
    const auto& c = theme.colours;
    const auto bounds = getLocalBounds().toFloat();
    const auto colour = accent.isTransparent() ? c.accent : accent;

    juce::Graphics::ScopedSaveState state (g);
    drawFrame (g, theme, bounds);
    const auto area = bounds.reduced (2.0f, 26.0f).withTrimmedBottom (-16.0f);

    g.setColour (c.grid);
    g.drawHorizontalLine ((int) area.getCentreY(), bounds.getX(), bounds.getRight());

    g.setColour (c.textDim);
    strokeDashed (g, makePath (shownInput, area), 1.4f, 4.0f, 4.0f);
    g.setColour (colour);
    g.strokePath (makePath (shownOutput, area), juce::PathStrokeType (2.2f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));

    // Legend.
    g.setFont (theme.ui (11.0f));
    auto x = bounds.getX() + 10.0f;
    const auto y = bounds.getY() + 15.0f;
    g.setColour (c.textDim);
    {
        juce::Path swatch;
        swatch.startNewSubPath (x, y);
        swatch.lineTo (x + 12.0f, y);
        strokeDashed (g, swatch, 1.5f, 4.0f, 2.0f);
    }
    x += 17.0f;
    g.setColour (c.textMuted);
    g.drawText ("Entrada", juce::Rectangle<float> (x, y - 7.0f, 50.0f, 14.0f), juce::Justification::centredLeft, false);
    x += textWidth (theme.ui (11.0f), "Entrada") + 12.0f;
    g.setColour (colour);
    g.fillRect (x, y - 1.0f, 12.0f, 2.0f);
    x += 17.0f;
    g.setColour (c.textMuted);
    g.drawText ("Salida", juce::Rectangle<float> (x, y - 7.0f, 50.0f, 14.0f), juce::Justification::centredLeft, false);
}

} // namespace pm::ui
