// SPDX-License-Identifier: AGPL-3.0-or-later
// Copyright (C) 2026 JoseFrMunoz
// This file is part of P.Melodies. See LICENSE for the full license text.

#include "ui/sat/SatController.h"

#include "PluginProcessor.h"

#include <cmath>

namespace pm::ui
{

namespace
{
const double spacing = std::pow (2.0, dsp::sat::minCrossoverSpacingOctaves);
} // namespace

SatController::SatController (PMelodiesProcessor& p) : processor (p) {}

namespace
{
float valueOf (const juce::RangedAudioParameter* p) { return p != nullptr ? p->convertFrom0to1 (p->getValue()) : 0.0f; }
} // namespace

int SatController::getNumBands() const
{
    return juce::jlimit (1, sat::maxBands, juce::roundToInt (valueOf (processor.getState().getParameter (param::id::satBands))) + 1);
}

int SatController::getSlopeIndex (int crossover) const
{
    return juce::jlimit (0, (int) dsp::sat::crossoverSlopes.size() - 1, juce::roundToInt (valueOf (&slopeParameter (crossover))));
}

void SatController::setSlopeIndex (int crossover, int slopeIndex)
{
    setRaw (slopeParameter (crossover), (float) juce::jlimit (0, (int) dsp::sat::crossoverSlopes.size() - 1, slopeIndex));
}

sat::BandParameters SatController::getBand (int band) const
{
    using param::SatField;
    band = juce::jlimit (0, sat::maxBands - 1, band);
    sat::BandParameters b;
    b.style = (dsp::sat::Style) juce::jlimit (0, dsp::sat::numStyles - 1, juce::roundToInt (getValue (band, SatField::style)));
    b.driveDb = getValue (band, SatField::drive);
    b.mix = getValue (band, SatField::mix) / 100.0f;
    b.feedback = getValue (band, SatField::feedback) / 100.0f;
    b.feedbackHz = getValue (band, SatField::feedbackFrequency);
    b.dynamics = getValue (band, SatField::dynamics) / 100.0f;
    b.toneDb = { getValue (band, SatField::low), getValue (band, SatField::mid), getValue (band, SatField::high),
                 getValue (band, SatField::presence) };
    b.levelDb = getValue (band, SatField::level);
    b.bypassed = getValue (band, SatField::bypass) >= 0.5f;
    return b;
}

double SatController::getSampleRate() const
{
    const auto rate = processor.getEngine().getSampleRate();
    return rate > 0.0 ? rate : 48000.0;
}

double SatController::topFrequency() const
{
    return dsp::sat::crossoverLimit (getSampleRate());
}

std::array<double, sat::maxCrossovers> SatController::getCrossovers() const
{
    std::array<float, sat::maxCrossovers> wanted {};
    for (int j = 0; j < sat::maxCrossovers; ++j)
        wanted[(size_t) j] = valueOf (&crossoverParameter (j));
    return sat::sanitiseCrossovers (wanted, getNumBands(), getSampleRate());
}

double SatController::lowerEdge (int band) const
{
    return band <= 0 ? dsp::sat::minCrossoverHz : getCrossovers()[(size_t) (band - 1)];
}

double SatController::upperEdge (int band) const
{
    return band >= getNumBands() - 1 ? topFrequency() : getCrossovers()[(size_t) band];
}

juce::RangedAudioParameter& SatController::parameter (int band, param::SatField field) const
{
    auto* p = processor.getState().getParameter (param::satBandId (juce::jlimit (0, sat::maxBands - 1, band), field));
    jassert (p != nullptr);
    return *p;
}

juce::RangedAudioParameter& SatController::crossoverParameter (int crossover) const
{
    auto* p = processor.getState().getParameter (param::satCrossoverId (juce::jlimit (0, sat::maxCrossovers - 1, crossover) + 1));
    jassert (p != nullptr);
    return *p;
}

juce::RangedAudioParameter& SatController::slopeParameter (int crossover) const
{
    auto* p = processor.getState().getParameter (param::satCrossoverSlopeId (juce::jlimit (0, sat::maxCrossovers - 1, crossover) + 1));
    jassert (p != nullptr);
    return *p;
}

float SatController::getValue (int band, param::SatField field) const
{
    const auto& p = parameter (band, field);
    return p.convertFrom0to1 (p.getValue());
}

void SatController::setSelectedBand (int band)
{
    band = juce::jlimit (0, getNumBands() - 1, band);
    if (band == selected)
        return;
    selected = band;
    if (onSelectionChanged)
        onSelectionChanged();
}

void SatController::setRaw (juce::RangedAudioParameter& p, float value)
{
    p.beginChangeGesture();
    p.setValueNotifyingHost (p.convertTo0to1 (value));
    p.endChangeGesture();
}

void SatController::setValue (int band, param::SatField field, float value)
{
    setRaw (parameter (band, field), value);
}

void SatController::beginGesture (int band, param::SatField field) { parameter (band, field).beginChangeGesture(); }

void SatController::setValueInGesture (int band, param::SatField field, float value)
{
    auto& p = parameter (band, field);
    p.setValueNotifyingHost (p.convertTo0to1 (value));
}

void SatController::endGesture (int band, param::SatField field) { parameter (band, field).endChangeGesture(); }

std::pair<double, double> SatController::crossoverLimits (int crossover) const
{
    const auto count = getNumBands() - 1;
    const auto hz = getCrossovers();
    const auto low = crossover <= 0 ? dsp::sat::minCrossoverHz : hz[(size_t) (crossover - 1)] * spacing;
    const auto high = crossover >= count - 1 ? topFrequency() : hz[(size_t) (crossover + 1)] / spacing;
    return { low, juce::jmax (low, high) };
}

void SatController::setCrossover (int crossover, double hz)
{
    beginCrossoverGesture (crossover);
    setCrossoverInGesture (crossover, hz);
    endCrossoverGesture (crossover);
}

void SatController::beginCrossoverGesture (int crossover) { crossoverParameter (crossover).beginChangeGesture(); }

void SatController::setCrossoverInGesture (int crossover, double hz)
{
    const auto [low, high] = crossoverLimits (crossover);
    auto& p = crossoverParameter (crossover);
    p.setValueNotifyingHost (p.convertTo0to1 ((float) juce::jlimit (low, high, hz)));
}

void SatController::endCrossoverGesture (int crossover) { crossoverParameter (crossover).endChangeGesture(); }

void SatController::copyBand (int from, int to)
{
    for (int f = 0; f < param::numSatFields; ++f)
    {
        const auto field = (param::SatField) f;
        setRaw (parameter (to, field), getValue (from, field));
    }
}

bool SatController::isWideEnough (int band) const { return upperEdge (band) / lowerEdge (band) >= spacing * spacing * 0.9999; }

bool SatController::canAddBand() const
{
    const auto count = getNumBands();
    if (count >= sat::maxBands)
        return false;
    for (int b = 0; b < count; ++b)
        if (isWideEnough (b))
            return true;
    return false;
}

int SatController::bandForFrequency (double hz) const
{
    const auto count = getNumBands();
    for (int b = 0; b < count - 1; ++b)
        if (hz < getCrossovers()[(size_t) b])
            return b;
    return count - 1;
}

int SatController::addBandAt (double hz)
{
    if (getNumBands() >= sat::maxBands || ! std::isfinite (hz))
        return -1;
    const auto band = bandForFrequency (hz);
    if (! isWideEnough (band))
        return -1;
    const auto low = lowerEdge (band) * spacing, high = upperEdge (band) / spacing;
    return splitBand (band, juce::jlimit (low, juce::jmax (low, high), hz));
}

int SatController::addBand()
{
    if (! canAddBand())
        return -1;

    const auto count = getNumBands();

    // The selected band, or the widest one if it is too narrow.
    auto band = getSelectedBand();
    if (! isWideEnough (band))
    {
        auto widest = 0.0;
        for (int b = 0; b < count; ++b)
            if (const auto ratio = upperEdge (b) / lowerEdge (b); ratio > widest)
            {
                widest = ratio;
                band = b;
            }
    }

    return splitBand (band, splitFrequency (lowerEdge (band), upperEdge (band)));
}

int SatController::splitBand (int band, double newCrossover)
{
    const auto count = getNumBands();
    const auto crossovers = getCrossovers();
    const auto soloMask = getSoloMask();
    std::array<int, sat::maxCrossovers> slopes {};
    for (int j = 0; j < sat::maxCrossovers; ++j)
        slopes[(size_t) j] = getSlopeIndex (j);

    // The count first: the wet path restarts (fades out) while the rest moves.
    setRaw (*processor.getState().getParameter (param::id::satBands), (float) count); // index count = count + 1 bands

    // Crossovers above the split move up one slot, with their slopes; the new one goes in the
    // middle of the band, with the slope of the crossover above it (or below, for the top band).
    for (int j = count - 1; j > band; --j)
    {
        setRaw (crossoverParameter (j), (float) crossovers[(size_t) (j - 1)]);
        setSlopeIndex (j, slopes[(size_t) (j - 1)]);
    }
    setRaw (crossoverParameter (band), (float) newCrossover);
    if (count > 1)
        setSlopeIndex (band, slopes[(size_t) (band < count - 1 ? band : band - 1)]);

    // Bands above move up one slot; the new upper half copies the band it came from.
    for (int b = count; b > band; --b)
        copyBand (b - 1, b);

    // The modulation follows the bands and crossovers (the new band copies the slots too).
    processor.getSatModulation().edit ([band] (sat::mod::Settings& m) { m.bandInserted (band); });

    const auto low = soloMask & ((1u << (unsigned) (band + 1)) - 1u);
    const auto high = (soloMask >> (unsigned) (band + 1)) << (unsigned) (band + 2);
    setSoloMask (low | high | (((soloMask >> (unsigned) band) & 1u) << (unsigned) (band + 1)));

    selected = band + 1;
    if (onSelectionChanged)
        onSelectionChanged();
    return band + 1;
}

void SatController::removeBand (int band)
{
    const auto count = getNumBands();
    if (count <= 1 || band < 0 || band >= count)
        return;

    const auto crossovers = getCrossovers();
    const auto soloMask = getSoloMask();

    setRaw (*processor.getState().getParameter (param::id::satBands), (float) (count - 2)); // index count − 2 = count − 1 bands

    // The first band gives its place to the second (crossover 0 goes); any other band to the
    // one below it (its lower crossover goes).
    const auto removedCrossover = band == 0 ? 0 : band - 1;
    for (int j = removedCrossover; j < count - 2; ++j)
    {
        setRaw (crossoverParameter (j), (float) crossovers[(size_t) (j + 1)]);
        setSlopeIndex (j, getSlopeIndex (j + 1));
    }

    for (int b = band; b < count - 1; ++b)
        copyBand (b + 1, b);

    // The modulation of the band (and of the crossover that went) goes with it.
    processor.getSatModulation().edit ([band] (sat::mod::Settings& m) { m.bandRemoved (band); });

    const auto low = soloMask & ((1u << (unsigned) band) - 1u);
    const auto high = (soloMask >> (unsigned) (band + 1)) << (unsigned) band;
    setSoloMask (low | high);

    selected = juce::jlimit (0, count - 2, band == 0 ? 0 : band - 1);
    if (onSelectionChanged)
        onSelectionChanged();
}

bool SatController::isSoloed (int band) const { return ((getSoloMask() >> (unsigned) band) & 1u) != 0; }

void SatController::setSoloed (int band, bool soloed)
{
    const auto bit = 1u << (unsigned) juce::jlimit (0, sat::maxBands - 1, band);
    setSoloMask (soloed ? getSoloMask() | bit : getSoloMask() & ~bit);
}

std::uint32_t SatController::getSoloMask() const { return processor.getSaturationSoloMask(); }

void SatController::setSoloMask (std::uint32_t mask) { processor.setSaturationSoloMask (mask & ((1u << sat::maxBands) - 1u)); }

} // namespace pm::ui
