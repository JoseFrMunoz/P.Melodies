// SPDX-License-Identifier: AGPL-3.0-or-later
// Copyright (C) 2026 JoseFrMunoz
// This file is part of P.Melodies. See LICENSE for the full license text.

#pragma once

#include <array>
#include <cstddef>

namespace pm::dsp::sat
{

inline constexpr int maxBands = 6;
inline constexpr int maxCrossovers = maxBands - 1;

/** Crossover slopes in dB/octave (§6). The index is stored in presets. */
inline constexpr std::array<int, 4> crossoverSlopes { 6, 12, 24, 48 };
inline constexpr int defaultSlopeIndex = 2; // 24 dB/oct

inline constexpr double minCrossoverHz = 20.0;
inline constexpr double maxCrossoverHz = 20000.0;
inline constexpr double minCrossoverSpacingOctaves = 1.0 / 3.0;

/** Highest crossover frequency at a (base) sample rate: below 20 kHz and Nyquist. */
double crossoverLimit (double baseSampleRate) noexcept;

/**
    Splits a signal into 1 to 6 bands whose plain sum is an allpass version of the input: flat
    magnitude, no added latency (docs/dsp/saturacion.md, §1).

    - Linkwitz-Riley crossovers (squared Butterworth): 12 dB/oct is LR2, 24 is LR4 and 48 is LR8.
      At 6 dB/oct the low band is a first-order low-pass and the high band is the rest (x − low),
      so the bands sum exactly to the input.
    - In an LR2 crossover the high band is delivered with its polarity inverted: low − high would
      notch, low + (−high) is an allpass. Every band is delivered "in summing polarity", so the
      caller always just adds them.
    - Phase compensation: each band also goes through the allpass of every crossover it did not
      cross (Lipshitz and Vanderkooy), so all bands share the same phase and sum flat.
    - Each filter is a TPT state-variable section (Simper), in double precision so 20 Hz
      crossovers stay exact at 8x oversampling. The TPT sections are exact bilinear transforms of
      the analog sections, so the analog identities (LP² + HP² = allpass) also hold digitally.
    - Each crossover has its own slope (P.P.'s review, 2026-12-21). The identities above hold
      per crossover, so mixed slopes still sum flat: a band only needs the allpass of each
      crossover above it, whatever that crossover's slope.
    - Moving a crossover glides its frequency over 20 ms (in octaves), recomputing the
      coefficients every 16 samples. Changing the number of bands or a slope resets the state:
      the module restarts its wet path for that (ModuleBase::needsCoreRestart()).

    No allocation: everything lives in fixed arrays.
*/
class CrossoverNetwork
{
public:
    static constexpr int maxChannels = 2;
    static constexpr double glideSeconds = 0.020;
    static constexpr int updateInterval = 16;

    void prepare (double sampleRate) noexcept;

    using SlopeIndices = std::array<int, maxCrossovers>;

    /** Number of bands (1–6) and the slope index (into crossoverSlopes) of each crossover. Resets the filter state. */
    void setStructure (int numBands, const SlopeIndices& slopeIndices) noexcept;

    /** True if setStructure() with these arguments would change anything (only the crossovers in use count). */
    bool isStructureDifferent (int numBands, const SlopeIndices& slopeIndices) const noexcept;

    /**
        Crossover frequencies in Hz, lowest first (only the first numBands − 1 are used). They
        must already be sorted and spaced (the module sanitises them). With jump, no glide.
    */
    void setFrequencies (const std::array<double, maxCrossovers>& hz, bool jump) noexcept;

    void reset() noexcept;

    /**
        Splits numSamples of each input channel. outputs[band * maxChannels + channel] receives
        the band (in summing polarity). Input and output buffers must not overlap.
    */
    void process (const float* const* input, int numChannels, float* const* outputs, int numSamples) noexcept;

    int getNumBands() const noexcept { return numBands; }
    int getSlopeIndex (int crossover) const noexcept { return slopes[(std::size_t) crossover]; }

    /** Frequency a crossover is at right now (mid-glide), before any modulation. */
    double getCurrentFrequency (int crossover) const noexcept;

    /** Frequency a crossover really uses right now: mid-glide and modulated. */
    double getAppliedFrequency (int crossover) const noexcept;

    bool isGliding() const noexcept { return glideRemaining > 0; }

    /**
        Modulation of the crossovers (§12, «Saturación: modulación»): octaves added to each one,
        reached linearly over rampSamples. A modulated crossover stops 1/3 octave from its
        neighbours and from the ends of the range (lowest, highest), without pushing them (answer 3):
        the room of each one is set by the one below as it ends up and by the knob of the one
        above, so they can never cross. Without modulation nothing changes.
    */
    void setModulation (const std::array<double, maxCrossovers>& octaves, int rampSamples) noexcept;

    /** Range a modulated crossover stays in (Hz): the module's limits for the knobs. */
    void setModulationRange (double lowestHz, double highestHz) noexcept;

    /** True while some crossover is modulated or returning from a modulation. */
    bool isModulated() const noexcept { return modulationActive; }

private:
    struct Section
    {
        double k = 0.0, a1 = 0.0, a2 = 0.0, a3 = 0.0;
    };

    struct Coefficients
    {
        double onePole = 0.0;       // TPT one-pole gain G = g / (1 + g)
        Section butterworth2;       // k = √2 (LR4)
        Section butterworth4a;      // the two sections of a 4th-order Butterworth (LR8)
        Section butterworth4b;
    };

    struct State
    {
        double s1 = 0.0, s2 = 0.0;
    };

    // Up to 7 sections per split (LR8), 2 per allpass (LR8).
    static constexpr int sectionsPerSplit = 7;
    static constexpr int sectionsPerAllpass = 2;

    struct ChannelState
    {
        std::array<std::array<State, sectionsPerSplit>, maxCrossovers> split {};
        std::array<std::array<std::array<State, sectionsPerAllpass>, maxCrossovers>, maxBands> allpass {};
    };

    void updateCoefficients() noexcept;
    void advanceGlide (int numSamples) noexcept;
    void advanceModulation (int numSamples) noexcept;
    void split (int crossover, State* s, double x, double& low, double& high) const noexcept;
    double allpass (int crossover, State* s, double x) const noexcept;

    double sampleRate = 44100.0;
    int numBands = 1;
    SlopeIndices slopes { defaultSlopeIndex, defaultSlopeIndex, defaultSlopeIndex, defaultSlopeIndex, defaultSlopeIndex };

    std::array<double, maxCrossovers> logFrequency {};
    std::array<double, maxCrossovers> logTarget {};
    std::array<double, maxCrossovers> logStep {};
    int glideRemaining = 0;
    int glideLength = 1;
    int samplesToUpdate = 0;

    // Modulation, in natural-log units of frequency.
    std::array<double, maxCrossovers> modulation {};
    std::array<double, maxCrossovers> modulationTarget {};
    std::array<double, maxCrossovers> modulationStep {};
    std::array<double, maxCrossovers> applied {}; // log frequency in use
    int modulationRemaining = 0;
    bool modulationActive = false;
    double lowestLog = 0.0, highestLog = 0.0;

    std::array<Coefficients, maxCrossovers> coefficients {};
    std::array<ChannelState, maxChannels> channels {};
};

} // namespace pm::dsp::sat
