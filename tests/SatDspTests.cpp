// SPDX-License-Identifier: AGPL-3.0-or-later
// Copyright (C) 2026 JoseFrMunoz
// This file is part of P.Melodies. See LICENSE for the full license text.
//
// Phase 3 tests of the saturation DSP pieces: the crossover network (flat reconstruction with 1
// to 6 bands and every slope, slopes and crossover levels), the saturation curves and the
// styles (identity at drive 0, level compensation, harmonic character, no DC).

#include "Measurement.h"
#include "TestHelpers.h"

#include "dsp/sat/Crossover.h"
#include "dsp/sat/SaturationCurves.h"
#include "dsp/sat/SaturationStyles.h"
#include "dsp/sat/StyleShaper.h"

#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>

using namespace pm;
using namespace pmtest;
using namespace pmtest::measure;
using namespace pm::dsp::sat;

namespace
{
/** Crossover frequencies spread over the spectrum for n bands (geometric between 60 Hz and 12 kHz). */
std::array<double, maxCrossovers> spreadCrossovers (int numBands)
{
    std::array<double, maxCrossovers> hz {};
    for (int j = 0; j < numBands - 1; ++j)
        hz[(size_t) j] = numBands == 2 ? 1000.0 : 60.0 * std::pow (12000.0 / 60.0, (double) j / (numBands - 2));
    return hz;
}

/** Runs the network on a mono buffer; returns every band. */
std::vector<std::vector<float>> splitMono (CrossoverNetwork& network, const std::vector<float>& input)
{
    const auto n = (int) input.size();
    std::vector<std::vector<float>> bands ((size_t) maxBands * CrossoverNetwork::maxChannels, std::vector<float> ((size_t) n));
    std::array<float*, maxBands * CrossoverNetwork::maxChannels> outputs {};
    for (size_t i = 0; i < outputs.size(); ++i)
        outputs[i] = bands[i].data();
    const float* in[] { input.data() };

    for (int start = 0; start < n; start += 512)
    {
        const auto length = std::min (512, n - start);
        std::array<float*, maxBands * CrossoverNetwork::maxChannels> offsetOutputs {};
        for (size_t i = 0; i < outputs.size(); ++i)
            offsetOutputs[i] = outputs[i] + start;
        const float* offsetInput[] { in[0] + start };
        network.process (offsetInput, 1, offsetOutputs.data(), length);
    }

    std::vector<std::vector<float>> result;
    for (int b = 0; b < network.getNumBands(); ++b)
        result.push_back (bands[(size_t) (b * CrossoverNetwork::maxChannels)]);
    return result;
}

std::vector<double> impulseOf (const std::vector<float>& signal)
{
    return std::vector<double> (signal.begin(), signal.end());
}

double rmsOf (const std::vector<float>& x, size_t start = 0)
{
    double sum = 0.0;
    for (auto i = start; i < x.size(); ++i)
        sum += (double) x[i] * x[i];
    return std::sqrt (sum / (double) (x.size() - start));
}
} // namespace

TEST_CASE ("Saturation crossovers: the bands sum flat with 1 to 6 bands and every slope", "[sat][crossover][phase3]")
{
    for (const auto rate : { 44100.0, 48000.0, 96000.0, 384000.0 })
    {
        for (int bands = 1; bands <= maxBands; ++bands)
        {
            for (int slope = 0; slope < (int) crossoverSlopes.size(); ++slope)
            {
                INFO ("rate " << rate << ", " << bands << " bands, " << crossoverSlopes[(size_t) slope] << " dB/oct");
                CrossoverNetwork network;
                network.prepare (rate);
                network.setStructure (bands, { slope, slope, slope, slope, slope });
                network.setFrequencies (spreadCrossovers (bands), true);

                // Long enough for the lowest crossover's allpass to ring out (60 Hz at 384 kHz).
                const auto length = 1 << 17;
                std::vector<float> impulse ((size_t) length, 0.0f);
                impulse[0] = 1.0f;
                const auto split = splitMono (network, impulse);

                std::vector<double> sum ((size_t) length, 0.0);
                for (const auto& band : split)
                    for (int i = 0; i < length; ++i)
                        sum[(size_t) i] += band[(size_t) i];

                auto worst = 0.0;
                for (double hz = 20.0; hz <= 20000.0; hz *= 1.06)
                    worst = std::max (worst, std::abs (magnitudeDbAt (sum, hz, rate)));
                CHECK (worst < 0.01);
            }
        }
    }
}

TEST_CASE ("Saturation crossovers: each crossover has its own slope and the bands still sum flat", "[sat][crossover][phase3]")
{
    // P.P.'s review (2026-12-21): a slope per crossover, as in Saturn 2. Every mix of slopes, in
    // every position, with up to 6 bands, must still sum to an allpass.
    const std::vector<CrossoverNetwork::SlopeIndices> mixes { { 0, 3, 1, 2, 0 }, { 3, 0, 2, 1, 3 }, { 1, 1, 0, 3, 2 },
                                                              { 2, 3, 3, 0, 1 }, { 0, 1, 2, 3, 0 }, { 3, 2, 1, 0, 3 } };
    for (const auto rate : { 44100.0, 96000.0 })
        for (int bands = 2; bands <= maxBands; ++bands)
            for (const auto& slopes : mixes)
            {
                INFO ("rate " << rate << ", " << bands << " bands, slopes " << slopes[0] << slopes[1] << slopes[2] << slopes[3]
                              << slopes[4]);
                CrossoverNetwork network;
                network.prepare (rate);
                network.setStructure (bands, slopes);
                network.setFrequencies (spreadCrossovers (bands), true);
                for (int j = 0; j < bands - 1; ++j)
                    CHECK (network.getSlopeIndex (j) == slopes[(size_t) j]);

                const auto length = 1 << 16;
                std::vector<float> impulse ((size_t) length, 0.0f);
                impulse[0] = 1.0f;
                const auto split = splitMono (network, impulse);

                std::vector<double> sum ((size_t) length, 0.0);
                for (const auto& band : split)
                    for (int i = 0; i < length; ++i)
                        sum[(size_t) i] += band[(size_t) i];

                auto worst = 0.0;
                for (double hz = 20.0; hz <= 20000.0; hz *= 1.06)
                    worst = std::max (worst, std::abs (magnitudeDbAt (sum, hz, rate)));
                CHECK (worst < 0.01);
            }

    // Each crossover cuts with its own slope: two octaves below a 48 dB/oct crossover the band
    // above it is far quieter than two octaves below a 6 dB/oct one.
    CrossoverNetwork network;
    network.prepare (96000.0);
    network.setStructure (3, { 0, 3, 0, 0, 0 });
    network.setFrequencies ({ 200.0, 4000.0, 8000.0, 12000.0, 16000.0 }, true);
    std::vector<float> impulse (1 << 15, 0.0f);
    impulse[0] = 1.0f;
    const auto split = splitMono (network, impulse);
    CHECK (magnitudeDbAt (impulseOf (split[1]), 50.0, 96000.0) == Catch::Approx (-12.3).margin (0.5));   // 6 dB/oct
    CHECK (magnitudeDbAt (impulseOf (split[2]), 1000.0, 96000.0) == Catch::Approx (-96.3).margin (1.5)); // 48 dB/oct

    // Only the crossovers in use count as a change of structure.
    CHECK_FALSE (network.isStructureDifferent (3, { 0, 3, 2, 1, 2 }));
    CHECK (network.isStructureDifferent (3, { 0, 2, 0, 0, 0 }));
    CHECK (network.isStructureDifferent (4, { 0, 3, 0, 0, 0 }));
}

TEST_CASE ("Saturation crossovers: slopes and levels at the crossover frequency", "[sat][crossover][phase3]")
{
    constexpr double rate = 96000.0;
    constexpr double fc = 1000.0;
    // Level of each side at the crossover (dB) and attenuation 2 octaves away (dB).
    struct Expected
    {
        int slopeIndex;
        double atCrossover;
        double twoOctaves;
    };
    // 6 dB/oct: first order, −3 dB at fc, 1/√(1 + 4²) two octaves away (−12.3 dB).
    // Linkwitz-Riley: −6 dB at fc; two octaves away, the square of a Butterworth of half the
    // order, 1/(1 + 4^n) (n = 1, 2, 4).
    const Expected cases[] { { 0, -3.01, -12.30 }, { 1, -6.02, -24.61 }, { 2, -6.02, -48.20 }, { 3, -6.02, -96.33 } };

    for (const auto& c : cases)
    {
        INFO (crossoverSlopes[(size_t) c.slopeIndex] << " dB/oct");
        CrossoverNetwork network;
        network.prepare (rate);
        network.setStructure (2, { c.slopeIndex, 0, 0, 0, 0 });
        std::array<double, maxCrossovers> hz {};
        hz[0] = fc;
        network.setFrequencies (hz, true);

        std::vector<float> impulse (1 << 15, 0.0f);
        impulse[0] = 1.0f;
        const auto split = splitMono (network, impulse);
        const auto low = impulseOf (split[0]);
        const auto high = impulseOf (split[1]);

        CHECK (magnitudeDbAt (low, fc, rate) == Catch::Approx (c.atCrossover).margin (0.05));
        CHECK (magnitudeDbAt (high, fc, rate) == Catch::Approx (c.atCrossover).margin (0.05));
        // The bilinear transform bends the skirt slightly (4 kHz at 96 kHz).
        CHECK (magnitudeDbAt (low, 4.0 * fc, rate) == Catch::Approx (c.twoOctaves).margin (0.5));
        CHECK (magnitudeDbAt (high, fc / 4.0, rate) == Catch::Approx (c.twoOctaves).margin (0.5));
        CHECK (std::abs (magnitudeDbAt (low, 30.0, rate)) < 0.05);
        CHECK (std::abs (magnitudeDbAt (high, 20000.0, rate)) < 0.05);
    }
}

TEST_CASE ("Saturation crossovers: every band has the same phase (any two adjacent bands also sum flat)", "[sat][crossover][phase3]")
{
    // With the compensation, bands b and b+1 together are the region between their outer
    // crossovers: inside it, the pair alone is flat.
    constexpr double rate = 48000.0;
    CrossoverNetwork network;
    network.prepare (rate);
    network.setStructure (4, { 2, 2, 2, 2, 2 });
    network.setFrequencies ({ 100.0, 1000.0, 10000.0, 0.0, 0.0 }, true);

    std::vector<float> impulse (1 << 16, 0.0f);
    impulse[0] = 1.0f;
    const auto split = splitMono (network, impulse);

    std::vector<double> middle (split[1].size());
    for (size_t i = 0; i < middle.size(); ++i)
        middle[i] = (double) split[1][i] + split[2][i];
    // Two octaves inside 100 Hz … 10 kHz the LR4 skirts are below −24 dB: the pair is within 0.1 dB.
    for (double hz = 400.0; hz <= 2500.0; hz *= 1.1)
        CHECK (std::abs (magnitudeDbAt (middle, hz, rate)) < 0.1);
}

TEST_CASE ("Saturation crossovers: gliding a crossover keeps the sum flat and smooth", "[sat][crossover][phase3]")
{
    constexpr double rate = 48000.0;
    CrossoverNetwork network;
    network.prepare (rate);
    network.setStructure (3, { 3, 3, 3, 3, 3 });
    network.setFrequencies ({ 200.0, 2000.0, 0.0, 0.0, 0.0 }, true);

    // A sine at 600 Hz while the first crossover sweeps 200 Hz → 1.5 kHz → 200 Hz, block by block.
    const auto length = (int) (2.0 * rate);
    std::vector<float> sine ((size_t) length);
    for (int i = 0; i < length; ++i)
        sine[(size_t) i] = 0.5f * (float) std::sin (twoPi * 600.0 * i / rate);

    std::vector<float> sum ((size_t) length, 0.0f);
    std::vector<std::vector<float>> bandData ((size_t) maxBands * 2, std::vector<float> (512));
    std::array<float*, maxBands * 2> outputs {};
    for (size_t i = 0; i < outputs.size(); ++i)
        outputs[i] = bandData[i].data();

    for (int start = 0; start < length; start += 256)
    {
        const auto position = (double) start / length;
        const auto hz = 200.0 * std::pow (7.5, position < 0.5 ? 2.0 * position : 2.0 - 2.0 * position);
        network.setFrequencies ({ hz, 2000.0, 0.0, 0.0, 0.0 }, false);
        const float* in[] { sine.data() + start };
        const auto n = std::min (256, length - start);
        network.process (in, 1, outputs.data(), n);
        for (int i = 0; i < n; ++i)
            for (int b = 0; b < 3; ++b)
                sum[(size_t) (start + i)] += outputs[(size_t) (b * 2)][i];
    }

    // The sum stays a 600 Hz sine of the same level, and nothing jumps.
    const auto settled = (int) (0.05 * rate);
    CHECK (std::abs (toDb (rmsOf (sum, (size_t) settled) / rmsOf (sine, (size_t) settled))) < 0.1);
    auto maxStep = 0.0f;
    for (int i = settled; i < length; ++i)
        maxStep = std::max (maxStep, std::abs (sum[(size_t) i] - sum[(size_t) (i - 1)]));
    const auto sineStep = 0.5f * (float) (twoPi * 600.0 / rate);
    CHECK (maxStep < 1.05f * sineStep);
}

TEST_CASE ("Saturation curves: slope 1 at zero, bounded, monotonic, and the identity at amount 0", "[sat][curves][phase3]")
{
    const Curve curves[] { Curve::make (CurveShape::tanh),          Curve::make (CurveShape::arctan),
                           Curve::make (CurveShape::algebraic),     Curve::make (CurveShape::cubic),
                           Curve::make (CurveShape::softKnee, 0.7f), Curve::make (CurveShape::hardClip),
                           Curve::make (CurveShape::asymmetric, 0.3f) };

    for (const auto& curve : curves)
    {
        INFO ("shape " << (int) curve.shape);
        CHECK (curve (0.0f) == 0.0f);
        CHECK ((curve (1.0e-3f) - curve (-1.0e-3f)) / 2.0e-3f == Catch::Approx (1.0f).margin (1.0e-3));

        auto previous = curve (-100.0f);
        for (float u = -100.0f; u <= 100.0f; u += 0.01f)
        {
            const auto y = curve (u);
            REQUIRE (y >= previous - 1.0e-6f);
            REQUIRE (std::abs (y) < 3.0f);
            previous = y;
        }

        for (const auto u : { -1.0f, -0.3f, 0.0f, 0.25f, 0.9f })
            CHECK (curve.withAmount (u, 0.0f) == u);
        // Small amounts are almost the identity at full scale, large ones saturate hard.
        CHECK (curve.withAmount (0.5f, 0.01f) == Catch::Approx (0.5f).margin (1.0e-3));
        CHECK (std::abs (curve.withAmount (1.0f, 20.0f)) < 0.2f);
    }
}

TEST_CASE ("Saturation curves: the fast tanh matches std::tanh", "[sat][curves][phase3]")
{
    auto worst = 0.0;
    auto previous = -2.0f;
    for (double x = -30.0; x <= 30.0; x += 1.0e-4)
    {
        const auto y = fastTanh ((float) x);
        worst = std::max (worst, std::abs (y - std::tanh (x)));
        REQUIRE (y >= previous); // monotonic
        REQUIRE (fastTanh ((float) -x) == -y); // odd
        previous = y;
    }
    CHECK (worst < 2.0e-7);
    CHECK (fastTanh (0.0f) == 0.0f);
    CHECK (fastTanh (1.0e-6f) == Catch::Approx (1.0e-6f).epsilon (1.0e-6));
    CHECK (fastTanh (1.0e30f) == 1.0f);
}

TEST_CASE ("Saturation styles: drive 0 leaves the signal untouched in every style", "[sat][styles][phase3]")
{
    constexpr double rate = 96000.0;
    const auto input = makeNoise (2, 20000, 0.9f, 3);

    for (int s = 0; s < numStyles; ++s)
    {
        INFO ("style " << s);
        StyleShaper shaper;
        shaper.prepare (rate);
        shaper.setStyle ((Style) s);
        shaper.setColourDepth (colourDepth (0.0f), 0);

        auto worst = 0.0f;
        for (int i = 0; i < input.getNumSamples(); ++i)
        {
            float frame[2] { input.getSample (0, i), input.getSample (1, i) };
            shaper.processFrame (frame, 2, curveAmount (0.0f, shaper.getTraits().hardness),
                                 CompensationTable::get().gain ((Style) s, 0.0f));
            worst = std::max ({ worst, std::abs (frame[0] - input.getSample (0, i)), std::abs (frame[1] - input.getSample (1, i)) });
        }
        CHECK (worst < 1.0e-6f);
    }
}

TEST_CASE ("Saturation styles: the level compensation keeps a -18 dBFS sine at its level", "[sat][styles][phase3]")
{
    const auto& table = CompensationTable::get();
    const auto peak = (float) (std::sqrt (2.0) * std::pow (10.0, -18.0 / 20.0));

    for (int s = 0; s < numStyles; ++s)
    {
        const auto& traits = traitsOf ((Style) s);
        for (float drive = 0.0f; drive <= 36.0f; drive += 1.3f)
        {
            INFO ("style " << s << ", drive " << drive);
            const auto amount = curveAmount (drive, traits.hardness);
            const auto gain = table.gain ((Style) s, drive);
            double sum = 0.0, sumSquares = 0.0;
            constexpr int period = 997;
            for (int n = 0; n < period; ++n)
            {
                const auto y = (double) gain * traits.curve.withAmount (peak * (float) std::sin (twoPi * n / period), amount);
                sum += y;
                sumSquares += y * y;
            }
            const auto mean = sum / period;
            const auto rmsDb = toDb (std::sqrt (sumSquares / period - mean * mean));
            CHECK (rmsDb == Catch::Approx (-18.0).margin (0.05));
        }
    }

    CHECK (table.gain (Style::tapeWarm, 0.0f) == 1.0f);
    // The louder the drive, the more a −18 dBFS sine is squashed and lifted back.
    CHECK (table.gain (Style::softStrong, 24.0f) > table.gain (Style::softStrong, 6.0f));
}

namespace
{
/** Harmonics of a 1 kHz-ish tone through one style, at a drive. */
HarmonicAnalysis styleHarmonics (Style style, float driveDb, double frequencyBin, float amplitude, double rate = 96000.0)
{
    constexpr int fftSize = 1 << 15;
    StyleShaper shaper;
    shaper.prepare (rate);
    shaper.setStyle (style);
    shaper.setColourDepth (colourDepth (driveDb), 0);
    const auto amount = curveAmount (driveDb, shaper.getTraits().hardness);
    const auto gain = CompensationTable::get().gain (style, driveDb);

    std::vector<float> out (fftSize);
    const auto warmUp = (int) rate; // the DC blocker and filters settle
    for (int i = -warmUp; i < fftSize; ++i)
    {
        float frame[1] { amplitude * (float) std::sin (twoPi * frequencyBin * i / fftSize) };
        shaper.processFrame (frame, 1, amount, gain);
        if (i >= 0)
            out[(size_t) i] = frame[0];
    }
    return analyseHarmonics (out.data(), fftSize, (int) frequencyBin);
}

double harmonicDb (const HarmonicAnalysis& h, int n)
{
    return toDb (h.harmonics[(size_t) (n - 2)] / h.fundamental);
}
} // namespace

TEST_CASE ("Saturation styles: the character of each family", "[sat][styles][phase3]")
{
    constexpr double bin1k = 341.0; // ≈ 1 kHz at 96 kHz with 32768 points
    constexpr float level = 0.3f;    // about −10 dBFS

    SECTION ("Tube: mostly even harmonics; Tape and Soft: odd ones")
    {
        for (const auto style : { Style::tubeClean, Style::tubeWarm, Style::tubeSaturated, Style::ampClean })
        {
            const auto h = styleHarmonics (style, 12.0f, bin1k, level);
            INFO ("style " << (int) style << ": H2 " << harmonicDb (h, 2) << " dB, H3 " << harmonicDb (h, 3) << " dB");
            CHECK (harmonicDb (h, 2) > harmonicDb (h, 3));
            CHECK (h.dc < 1.0e-4); // the DC blocker removes the offset of the asymmetric curve
        }
        for (const auto style : { Style::tapeWarm, Style::softSmooth, Style::softStrong, Style::clipperSoft })
        {
            const auto h = styleHarmonics (style, 12.0f, bin1k, level);
            INFO ("style " << (int) style << ": H2 " << harmonicDb (h, 2) << " dB, H3 " << harmonicDb (h, 3) << " dB");
            CHECK (harmonicDb (h, 3) > harmonicDb (h, 2) + 30.0);
        }
    }

    SECTION ("More drive, more distortion; the saturated variants distort more than the clean ones")
    {
        for (int s = 0; s < numStyles; ++s)
        {
            INFO ("style " << s);
            const auto low = styleHarmonics ((Style) s, 6.0f, bin1k, level);
            const auto high = styleHarmonics ((Style) s, 18.0f, bin1k, level);
            CHECK (high.thd > low.thd);
        }
        CHECK (styleHarmonics (Style::tapeSaturated, 12.0f, bin1k, level).thd > styleHarmonics (Style::tapeClean, 12.0f, bin1k, level).thd);
        CHECK (styleHarmonics (Style::tubeSaturated, 12.0f, bin1k, level).thd > styleHarmonics (Style::tubeClean, 12.0f, bin1k, level).thd);
        CHECK (styleHarmonics (Style::softStrong, 12.0f, bin1k, level).thd > styleHarmonics (Style::softSubtle, 12.0f, bin1k, level).thd);
        CHECK (styleHarmonics (Style::transformerThick, 12.0f, bin1k, level).thd > styleHarmonics (Style::transformerSoft, 12.0f, bin1k, level).thd);
        CHECK (styleHarmonics (Style::ampCrunch, 12.0f, bin1k, level).thd > styleHarmonics (Style::ampClean, 12.0f, bin1k, level).thd);
    }

    SECTION ("Transformer saturates the lows more; tape saturates the highs more")
    {
        constexpr double bin60 = 21.0;   // ≈ 62 Hz
        constexpr double bin5k = 1707.0; // ≈ 5 kHz
        constexpr double bin500 = 171.0; // ≈ 500 Hz
        CHECK (styleHarmonics (Style::transformerThick, 12.0f, bin60, level).thd
               > 2.0 * styleHarmonics (Style::transformerThick, 12.0f, bin1k, level).thd);
        CHECK (styleHarmonics (Style::tapeWarm, 12.0f, bin5k, level).thd > 1.5 * styleHarmonics (Style::tapeWarm, 12.0f, bin500, level).thd);
    }

    SECTION ("The hard clipper has more high harmonics than the soft one")
    {
        // At 15 dB of drive both clip a −10 dBFS tone; the hard one with sharp corners.
        const auto soft = styleHarmonics (Style::clipperSoft, 15.0f, bin1k, level);
        const auto hard = styleHarmonics (Style::clipperHard, 15.0f, bin1k, level);
        INFO ("H9 " << harmonicDb (hard, 9) << " / " << harmonicDb (soft, 9) << ", H15 " << harmonicDb (hard, 15) << " / "
                    << harmonicDb (soft, 15));
        CHECK (harmonicDb (hard, 9) > harmonicDb (soft, 9) + 6.0);
        CHECK (harmonicDb (hard, 15) > harmonicDb (soft, 15) + 6.0);
    }
}

TEST_CASE ("Saturation styles: the colour grows with the drive", "[sat][styles][phase3]")
{
    // Tape and Amp lose highs as the drive grows; a quiet tone (linear region) shows the colour.
    constexpr double rate = 96000.0;
    const auto levelAt = [rate] (Style style, float driveDb, double hz)
    {
        StyleShaper shaper;
        shaper.prepare (rate);
        shaper.setStyle (style);
        shaper.setColourDepth (colourDepth (driveDb), 0);
        const auto amount = curveAmount (driveDb, shaper.getTraits().hardness);
        const auto gain = CompensationTable::get().gain (style, driveDb);
        std::vector<float> out (48000);
        for (int i = 0; i < (int) out.size(); ++i)
        {
            float frame[1] { 0.001f * (float) std::sin (twoPi * hz * i / rate) };
            shaper.processFrame (frame, 1, amount, gain);
            out[(size_t) i] = frame[0];
        }
        return toDb (rmsOf (out, 24000) / (0.001 / std::sqrt (2.0)));
    };

    for (const auto style : { Style::tapeSaturated, Style::ampCrunch })
    {
        INFO ("style " << (int) style);
        const auto tilt = [&] (float drive) { return levelAt (style, drive, 15000.0) - levelAt (style, drive, 300.0); };
        CHECK (std::abs (tilt (0.0f)) < 0.01);
        CHECK (tilt (12.0f) < -1.0);
        CHECK (tilt (24.0f) < tilt (12.0f) - 1.0);
    }

    // The amp pushes the mids.
    CHECK (levelAt (Style::ampClean, 24.0f, 800.0) - levelAt (Style::ampClean, 24.0f, 100.0) > 2.0);
}

TEST_CASE ("Saturation styles: report of the distortion of each style", "[.sat-report]")
{
    // Not a check: prints the THD of a 1 kHz tone at −12 dBFS for docs/dsp/saturacion.md.
    constexpr double bin1k = 341.0;
    const auto level = (float) std::pow (10.0, -12.0 / 20.0);
    for (int s = 0; s < numStyles; ++s)
    {
        juce::String line ("style " + juce::String (s) + ":");
        for (const auto drive : { 3.0f, 6.0f, 12.0f, 18.0f, 24.0f })
        {
            const auto h = styleHarmonics ((Style) s, drive, bin1k, level);
            line << "  " << juce::String (100.0 * h.thd, 2) << " %";
        }
        WARN (line);
    }
}
