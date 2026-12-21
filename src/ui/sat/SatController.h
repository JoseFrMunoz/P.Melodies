// SPDX-License-Identifier: AGPL-3.0-or-later
// Copyright (C) 2026 JoseFrMunoz
// This file is part of P.Melodies. See LICENSE for the full license text.

#pragma once

#include "core/Parameters.h"
#include "modules/sat/SatParameters.h"

#include <juce_audio_processors/juce_audio_processors.h>

#include <cstdint>
#include <functional>
#include <utility>

namespace pm
{
class PMelodiesProcessor;
}

namespace pm::ui
{

/**
    The saturation's bands as the interface sees them (§6, answers in §12): reads and writes the
    parameters (every change inside a gesture), keeps the selected band, adds and removes bands
    and holds the solo of each band. Shared by the display and the band editor. Message thread only.

    Bands are ordered by frequency: band b lies between crossovers b − 1 and b. Adding a band
    splits the selected one in its middle (in octaves) and the new upper half copies its settings;
    removing one lets its lower neighbour (or the upper one, for the first band) take its place.
    The parameters of the bands above move with them, so each band keeps its settings and each
    crossover its slope.
*/
class SatController
{
public:
    explicit SatController (PMelodiesProcessor& processor);

    PMelodiesProcessor& getProcessor() noexcept { return processor; }

    int getNumBands() const;

    /** Slope of a crossover, as an index into dsp::sat::crossoverSlopes (each crossover has its own). */
    int getSlopeIndex (int crossover) const;
    void setSlopeIndex (int crossover, int slopeIndex);
    sat::BandParameters getBand (int band) const;

    /** Sample rate the audio runs at (48 kHz before the plugin is prepared). */
    double getSampleRate() const;

    /** Crossovers as the audio uses them: sorted, spaced, inside the range (Hz). */
    std::array<double, sat::maxCrossovers> getCrossovers() const;

    /** Edges of a band in Hz: 20 Hz below the first one, the top limit above the last one. */
    double lowerEdge (int band) const;
    double upperEdge (int band) const;
    double topFrequency() const;

    juce::RangedAudioParameter& parameter (int band, param::SatField field) const;
    juce::RangedAudioParameter& crossoverParameter (int crossover) const;
    juce::RangedAudioParameter& slopeParameter (int crossover) const;
    float getValue (int band, param::SatField field) const;

    // Selection (always a valid band).
    int getSelectedBand() const noexcept { return juce::jlimit (0, getNumBands() - 1, selected); }
    void setSelectedBand (int band);
    std::function<void()> onSelectionChanged;

    /** True when a band can be added: fewer than 6 and some band at least 2/3 octave wide. */
    bool canAddBand() const;

    /**
        Splits the selected band (or the widest one, if the selected one is too narrow to hold two
        bands 1/3 octave wide). The new band copies its settings and is selected. Returns its
        index, or −1 when no band can be added.
    */
    int addBand();

    /**
        Splits the band under `hz` there (the double click on the display, P.P.'s review of
        2026-12-21): the new crossover goes at `hz`, moved in if needed to stay 1/3 octave from
        the band's edges. The new upper part copies the band and is selected. Returns its index,
        or −1 when there are 6 bands or that band is too narrow.
    */
    int addBandAt (double hz);

    /** Band whose range holds `hz`. */
    int bandForFrequency (double hz) const;

    bool canRemoveBand() const { return getNumBands() > 1; }
    void removeBand (int band);

    /** Where a crossover can go: at least 1/3 octave from its neighbours and the range ends. */
    std::pair<double, double> crossoverLimits (int crossover) const;

    void setCrossover (int crossover, double hz);
    void beginCrossoverGesture (int crossover);
    void setCrossoverInGesture (int crossover, double hz);
    void endCrossoverGesture (int crossover);

    void setValue (int band, param::SatField field, float value);
    void beginGesture (int band, param::SatField field);
    void setValueInGesture (int band, param::SatField field, float value);
    void endGesture (int band, param::SatField field);

    // Solo of several bands at once: interface state (not a parameter, §12).
    bool isSoloed (int band) const;
    void setSoloed (int band, bool soloed);
    std::uint32_t getSoloMask() const;

    /** Middle of a band in octaves (where a split puts the new crossover). */
    static double splitFrequency (double lower, double upper) noexcept { return std::sqrt (lower * upper); }

private:
    void setRaw (juce::RangedAudioParameter& p, float value);
    void copyBand (int from, int to);
    int splitBand (int band, double hz);
    bool isWideEnough (int band) const;
    void setSoloMask (std::uint32_t mask);

    PMelodiesProcessor& processor;
    int selected = 0;
};

} // namespace pm::ui
