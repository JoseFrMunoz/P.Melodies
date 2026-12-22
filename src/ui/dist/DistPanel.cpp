// SPDX-License-Identifier: AGPL-3.0-or-later
// Copyright (C) 2026 JoseFrMunoz
// This file is part of P.Melodies. See LICENSE for the full license text.

#include "ui/dist/DistPanel.h"

#include "PluginProcessor.h"
#include "ui/ModuleInfo.h"
#include "core/ValueFormat.h"
#include "ui/theme/LookAndFeel.h"

namespace pm::ui
{

namespace
{
juce::String text (const char* utf8) { return juce::String (juce::CharPointer_UTF8 (utf8)); }

struct KnobSpec
{
    const char* id;
    const char* label;
    const char* help; // UTF-8
};

const std::array<KnobSpec, DistPanel::numKnobs> knobSpecs { {
    { param::id::distPreHp, "Pre HP",
      "Pre HP\nQuita graves antes de distorsionar (12 dB/oct): por ejemplo, una 808 sin su subgrave. La parte seca del "
      "Mix no se filtra. A 20 Hz no hace nada." },
    { param::id::distPreLp, "Pre LP",
      "Pre LP\nQuita agudos antes de distorsionar (12 dB/oct). La parte seca del Mix no se filtra. A 20 kHz no hace nada." },
    { param::id::distDrive, "Drive",
      "Drive\nEmpuja la se\xc3\xb1" "al contra la curva del modo. No se compensa: subir el drive sube el volumen, y se "
      "ajusta con Salida." },
    { param::id::distTone, "Tono",
      "Tono\nInclina el sonido distorsionado alrededor de 1 kHz: con +6, los agudos suben 6 dB y los graves bajan 6 dB." },
    { param::id::distMix, "Mix", "Mix\nMezcla de la se\xc3\xb1" "al original y la distorsionada: distorsi\xc3\xb3n en paralelo." },
    { param::id::distOutput, "Salida", "Salida\nVolumen final, despu\xc3\xa9s del Mix." },
    { param::id::distBits, "Bits",
      "Bits (solo en Bitcrusher)\nResoluci\xc3\xb3n de la se\xc3\xb1" "al, de 1 a 16 bits, tambi\xc3\xa9n con decimales. Con 1 bit "
      "quedan tres niveles; el silencio sigue en silencio." },
    { param::id::distRate, "Frecuencia",
      "Frecuencia (solo en Downsample)\nNueva frecuencia de muestreo, sin filtro previo: lo que pasa de su mitad se "
      "pliega. A la frecuencia del proyecto o m\xc3\xa1s, no hace nada." },
} };

juce::String signedNumber (float v, int decimals)
{
    return (v > 0.5f * std::pow (10.0f, (float) -decimals) ? "+" : "") + format::compact (v, decimals, true);
}
} // namespace

DistPanel::DistPanel (PMelodiesProcessor& p) : processor (p), oversampling (param::distOversamplingNames())
{
    setTitle (text ("Distorsi\xc3\xb3n"));
    auto& state = processor.getState();
    oversampling.attachTo (*state.getParameter (param::id::distOversampling));
    oversampling.setTooltip (text ("Oversampling\nProcesa la distorsi\xc3\xb3n a 2, 4 u 8 veces la frecuencia de muestreo para "
                                   "reducir el aliasing (tonos falsos). En Bitcrusher y Downsample, Off es la versi\xc3\xb3n "
                                   "m\xc3\xa1s cruda. Si la calidad global es mayor, manda la global. La latencia del plugin "
                                   "no cambia."));

    modes.attachTo (*state.getParameter (param::id::distType));

    for (size_t i = 0; i < knobs.size(); ++i)
    {
        const auto& spec = knobSpecs[i];
        knobs[i] = std::make_unique<Knob> (*state.getParameter (spec.id), spec.label);
        knobs[i]->setTooltip (text (spec.help));
        addAndMakeVisible (*knobs[i]);
    }

    lookAndFeelChanged(); // accent colours of the current theme (again once inside the window)

    const auto hertz = [] (float v) { return format::frequency (v); };
    findKnob (param::id::distPreHp)->setFormatter (hertz);
    findKnob (param::id::distPreLp)->setFormatter (hertz);
    findKnob (param::id::distRate)->setFormatter (hertz);
    findKnob (param::id::distDrive)->setFormatter ([] (float v) { return format::compact (v, 1) + " dB"; });
    findKnob (param::id::distTone)->setFormatter ([] (float v) { return signedNumber (v, 1); });
    findKnob (param::id::distMix)->setFormatter ([] (float v) { return format::percent (v); });
    findKnob (param::id::distOutput)->setFormatter ([] (float v) { return signedNumber (v, 1) + " dB"; });
    findKnob (param::id::distBits)->setFormatter ([] (float v) { return format::compact (v, 1); });

    for (auto* c : std::initializer_list<juce::Component*> { &oversampling, &modes, &curve, &wave })
        addAndMakeVisible (c);

    // Frames left from before the window opened are stale.
    auto& frames = processor.getEngine().getDistortionScope().getFrames();
    frames.discard (frames.getNumReady());

    refresh();
}

float DistPanel::read (const char* parameterId) const
{
    const auto* value = processor.getState().getRawParameterValue (parameterId);
    return value != nullptr ? value->load() : 0.0f;
}

Knob* DistPanel::findKnob (const juce::String& parameterId) noexcept
{
    for (auto& k : knobs)
        if (k->getParameter().getParameterID() == parameterId)
            return k.get();
    return nullptr;
}

void DistPanel::updateScope()
{
    auto& scope = processor.getEngine().getDistortionScope();
    wave.setSampleRate (scope.getSampleRate());

    auto& fifo = scope.getFrames();
    if (! isVisible())
    {
        fifo.discard (fifo.getNumReady());
        return;
    }

    scratch.resize ((size_t) juce::jmax (1, fifo.getNumReady()));
    const auto n = fifo.pop (scratch.data(), (int) scratch.size());
    wave.push (scratch.data(), n);
}

juce::String DistPanel::subtitle() const
{
    return "Modo " + chainStatus() + text (" \xc2\xb7 banda completa");
}

juce::String DistPanel::chainStatus() const
{
    return param::distModeNames()[juce::jlimit (0, dsp::dist::numModes - 1, juce::roundToInt (read (param::id::distType)))];
}

void DistPanel::refresh()
{
    const auto mode = (dsp::dist::Mode) juce::jlimit (0, dsp::dist::numModes - 1, juce::roundToInt (read (param::id::distType)));
    curve.setCurve (mode, read (param::id::distDrive), read (param::id::distBits));

    // Bits and Frecuencia only work in their modes (design 04): elsewhere they are dimmed.
    findKnob (param::id::distBits)->setEnabled (dsp::dist::usesBits (mode));
    findKnob (param::id::distRate)->setEnabled (dsp::dist::usesRate (mode));

    if (const auto s = subtitle(); s != shownSubtitle)
    {
        shownSubtitle = s;
        repaint (headerArea);
    }
}

void DistPanel::lookAndFeelChanged()
{
    const auto colour = themeOf (*this).moduleColour (ModuleId::distortion);
    modes.setAccentColour (colour);
    curve.setAccentColour (colour);
    wave.setAccentColour (colour);
    for (auto& knob : knobs)
        knob->setAccentColour (colour);
}

void DistPanel::paint (juce::Graphics& g)
{
    const auto& theme = themeOf (*this);
    const auto& c = theme.colours;
    g.fillAll (c.background);

    // Header: colour, title and what it is doing now.
    auto header = headerArea;
    const auto title = text ("Distorsi\xc3\xb3n");
    g.setColour (theme.moduleColour (ModuleId::distortion));
    g.fillRoundedRectangle (juce::Rectangle<float> (10.0f, 10.0f).withCentre ({ (float) header.getX() + 5.0f, (float) header.getCentreY() }), 3.0f);
    header.removeFromLeft (20);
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

    // Knob card, with the group of the two knobs that only work in some modes.
    const auto card = knobCard.toFloat().reduced (0.5f);
    g.setColour (c.panelRaised);
    g.fillRoundedRectangle (card, theme.metrics.radiusCard);
    g.setColour (c.border);
    g.drawRoundedRectangle (card, theme.metrics.radiusCard, 1.0f);
    g.fillRect (groupDivider);
    g.setColour (c.textMuted);
    g.setFont (theme.label());
    g.drawText ("SOLO EN BITCRUSHER Y DOWNSAMPLE", groupLabel, juce::Justification::centredLeft, false);

    // A dimmed knob gets the dashed outline of design 04.
    for (const auto i : { numMainKnobs, numMainKnobs + 1 })
        if (! knobs[(size_t) i]->isEnabled())
        {
            juce::Path outline;
            outline.addRoundedRectangle (knobs[(size_t) i]->getBounds().toFloat().reduced (0.5f), theme.metrics.radiusCard);
            const float pattern[] { 3.0f, 3.0f };
            juce::Path dashed;
            juce::PathStrokeType (1.0f).createDashedStroke (dashed, outline, pattern, 2);
            g.setColour (c.borderStrong);
            g.fillPath (dashed);
        }
}

void DistPanel::resized()
{
    const auto& theme = themeOf (*this);
    auto area = getLocalBounds().reduced (16, 12);
    headerArea = area.removeFromTop (28);

    {
        auto row = headerArea;
        const auto w = oversampling.getPreferredBounds().getWidth();
        oversampling.setBounds (row.removeFromRight (w).withSizeKeepingCentre (w, 25));
        row.removeFromRight (8);
        oversamplingLabel = row.removeFromRight ((int) std::ceil (textWidth (theme.label(), "OVERSAMPLING")) + 4);
    }

    area.removeFromTop (8);
    modes.setBounds (area.removeFromTop (cardsHeight));

    area.removeFromTop (8);
    auto displays = area.removeFromTop (displayHeight);
    curve.setBounds (displays.removeFromLeft (curveWidth));
    displays.removeFromLeft (10);
    wave.setBounds (displays);

    // Knob card: the six main knobs spread over the left part, then the group of two.
    area.removeFromTop (8);
    knobCard = area;
    auto inside = knobCard.reduced (12, 6);
    const auto knobSize = knobs[0]->getPreferredBounds();

    const auto groupLabelWidth = (int) std::ceil (textWidth (theme.label(), "SOLO EN BITCRUSHER Y DOWNSAMPLE")) + 4;
    const auto groupKnobWidth = juce::jmax (knobs[(size_t) numMainKnobs]->getPreferredBounds().getWidth(),
                                            knobs[(size_t) numMainKnobs + 1]->getPreferredBounds().getWidth()) + 12;
    auto group = inside.removeFromRight (juce::jmax (groupLabelWidth, 2 * groupKnobWidth + 8));
    groupDivider = juce::Rectangle<int> (group.getX() - 12, inside.getY() + 4, 1, inside.getHeight() - 8);
    inside.removeFromRight (24);

    groupLabel = group.removeFromTop (14);
    auto groupRow = group.withSizeKeepingCentre (group.getWidth(), juce::jmin (group.getHeight(), knobSize.getHeight() + 4));
    knobs[(size_t) numMainKnobs]->setBounds (groupRow.removeFromLeft (groupKnobWidth));
    groupRow.removeFromLeft (8);
    knobs[(size_t) numMainKnobs + 1]->setBounds (groupRow.removeFromLeft (groupKnobWidth));

    const auto slotWidth = (float) inside.getWidth() / (float) numMainKnobs;
    for (int i = 0; i < numMainKnobs; ++i)
    {
        const auto w = juce::jmax (knobSize.getWidth(), knobs[(size_t) i]->getPreferredBounds().getWidth());
        const auto centreX = inside.getX() + (int) std::round (slotWidth * ((float) i + 0.5f));
        knobs[(size_t) i]->setBounds (juce::Rectangle<int> (w, knobSize.getHeight()).withCentre ({ centreX, inside.getCentreY() }));
    }
}

} // namespace pm::ui
