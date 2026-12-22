// SPDX-License-Identifier: AGPL-3.0-or-later
// Copyright (C) 2026 JoseFrMunoz
// This file is part of P.Melodies. See LICENSE for the full license text.

#pragma once

#include "ui/components/Knob.h"
#include "ui/components/SegmentedSelector.h"
#include "ui/dist/DistDisplays.h"

#include <array>
#include <memory>
#include <vector>

namespace pm
{
class PMelodiesProcessor;
}

namespace pm::ui
{

/**
    The distortion module's page (design 04):

        Distorsión  Modo Fuzz · banda completa                     OVERSAMPLING [Off 2x 4x 8x]
        [Hard clip] [Foldback] [Rectificador] [Fuzz] [Bitcrusher] [Downsample]
        ┌ transfer curve ┐ ┌ waveform: input dashed, output solid ────────────────┐
        Pre HP  Pre LP  Drive  Tono  Mix  Salida  │ SOLO EN BITCRUSHER Y DOWNSAMPLE: Bits  Frecuencia

    Bits works only in Bitcrusher and Frecuencia only in Downsample: outside them they are dimmed.
*/
class DistPanel final : public juce::Component
{
public:
    explicit DistPanel (PMelodiesProcessor& processor);

    /** 30 times a second while visible: values changed elsewhere, curve, dimmed knobs. */
    void refresh();

    /** Always (also while hidden): takes the waveform frames, so stale ones never pile up. */
    void updateScope();

    /** "Modo Fuzz · banda completa". */
    juce::String subtitle() const;

    /** "Fuzz", for the chain panel. */
    juce::String chainStatus() const;

    // For tests and screenshots.
    DistModeCards& getModeCards() noexcept { return modes; }
    SegmentedSelector& getOversamplingSelector() noexcept { return oversampling; }
    DistCurveView& getCurveView() noexcept { return curve; }
    DistWaveView& getWaveView() noexcept { return wave; }
    Knob& getKnob (int index) noexcept { return *knobs[(size_t) index]; }
    Knob* findKnob (const juce::String& parameterId) noexcept;

    static constexpr int numKnobs = 8; // the last two: Bits and Frecuencia
    static constexpr int numMainKnobs = 6;
    static constexpr int cardsHeight = 56;
    static constexpr int displayHeight = 176;
    static constexpr int curveWidth = 220;

    void paint (juce::Graphics&) override;
    void resized() override;
    void lookAndFeelChanged() override;

private:
    float read (const char* parameterId) const;

    PMelodiesProcessor& processor;
    SegmentedSelector oversampling;
    DistModeCards modes;
    DistCurveView curve;
    DistWaveView wave;
    std::array<std::unique_ptr<Knob>, numKnobs> knobs;
    std::vector<dsp::dist::ScopeFrame> scratch;

    juce::Rectangle<int> headerArea, oversamplingLabel, knobCard, groupLabel, groupDivider;
    juce::String shownSubtitle;
};

} // namespace pm::ui
