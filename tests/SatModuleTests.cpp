// SPDX-License-Identifier: AGPL-3.0-or-later
// Copyright (C) 2026 JoseFrMunoz
// This file is part of P.Melodies. See LICENSE for the full license text.
//
// Phase 3 tests of the multiband saturation module: bit-exact when neutral (drive 0, mix 0 %),
// feedback that never runs away and dies out, aliasing with oversampling, solo and bypass per
// band, mix, level, tone, dynamics, level compensation, changes without clicks and real-time
// safety.

#include "AllocationTracker.h"
#include "Measurement.h"
#include "TestHelpers.h"

#include "core/AudioEngine.h"
#include "modules/sat/SaturationModule.h"

#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>

using namespace pm;
using namespace pmtest;
using dsp::sat::Style;

namespace
{
/** A SaturationModule on its own, processed in blocks like the chain does. */
struct SatRig
{
    explicit SatRig (double rate = 48000.0, int block = 256, int channels = 2, int minimumOversampling = 0)
        : sampleRate (rate), blockSize (block)
    {
        module.setMinimumOversamplingIndex (minimumOversampling);
        module.prepare ({ rate, (juce::uint32) block, (juce::uint32) channels });
    }

    sat::Parameters& p() noexcept { return parameters.sat; }
    sat::BandParameters& band (int b) noexcept { return parameters.sat.bands[(size_t) b]; }

    juce::AudioBuffer<float> run (const juce::AudioBuffer<float>& input, const std::function<void (int startSample)>& beforeBlock = {})
    {
        juce::AudioBuffer<float> output (input);
        for (int start = 0; start < output.getNumSamples(); start += blockSize)
        {
            const auto n = juce::jmin (blockSize, output.getNumSamples() - start);
            if (beforeBlock)
                beforeBlock (start);
            module.setParameters (parameters);
            auto block = juce::dsp::AudioBlock<float> (output).getSubBlock ((size_t) start, (size_t) n);
            module.process (block, nullptr);
        }
        return output;
    }

    int latency() const noexcept { return module.getLatencySamples(); }

    sat::SaturationModule module;
    ModuleParameters parameters;
    double sampleRate;
    int blockSize;
};

/** The input delayed by the module latency: what a neutral module outputs. */
juce::AudioBuffer<float> delayed (const juce::AudioBuffer<float>& input, int latency)
{
    juce::AudioBuffer<float> out (input.getNumChannels(), input.getNumSamples());
    out.clear();
    for (int ch = 0; ch < input.getNumChannels(); ++ch)
        for (int i = latency; i < input.getNumSamples(); ++i)
            out.setSample (ch, i, input.getSample (ch, i - latency));
    return out;
}

bool identical (const juce::AudioBuffer<float>& a, const juce::AudioBuffer<float>& b)
{
    for (int ch = 0; ch < a.getNumChannels(); ++ch)
        for (int i = 0; i < a.getNumSamples(); ++i)
            if (a.getSample (ch, i) != b.getSample (ch, i))
                return false;
    return true;
}

double rmsOf (const juce::AudioBuffer<float>& x, int channel, int start, int end)
{
    double sum = 0.0;
    for (int i = start; i < end; ++i)
        sum += (double) x.getSample (channel, i) * x.getSample (channel, i);
    return std::sqrt (sum / (end - start));
}

/** Three bands split at 300 Hz and 3 kHz (24 dB/oct). */
void threeBands (sat::Parameters& p)
{
    p.numBands = 3;
    p.slopeIndices = { 2, 2, 2, 2, 2 };
    p.crossovers = { 300.0f, 3000.0f, 6000.0f, 10000.0f, 15000.0f };
}

/** Amplitude of a sine at `hz` in x[start, end), by least squares. */
double toneAmplitude (const juce::AudioBuffer<float>& x, int channel, int start, int end, double hz, double rate)
{
    return measure::fitSine (x.getReadPointer (channel), start, end, hz, rate).amplitude;
}
} // namespace

TEST_CASE ("Saturation module: drive 0 and mix 0 % leave the sound untouched, bit for bit", "[sat][module][phase3]")
{
    const auto input = makeNoise (2, 48000, 0.9f, 5);

    for (const auto minimumOversampling : { 0, 1, 3 })
    {
        INFO ("minimum oversampling index " << minimumOversampling);

        SECTION ("Defaults: one band, Cinta cálida, drive 0")
        {
            SatRig rig (48000.0, 256, 2, minimumOversampling);
            CHECK (identical (rig.run (input), delayed (input, rig.latency())));
            CHECK_FALSE (rig.module.isWetPathComputed());
        }

        SECTION ("Six bands, every style, drive 0")
        {
            SatRig rig (48000.0, 256, 2, minimumOversampling);
            rig.p().numBands = 6;
            for (int b = 0; b < sat::maxBands; ++b)
                rig.band (b).style = (Style) (b * 2);
            CHECK (identical (rig.run (input), delayed (input, rig.latency())));
        }

        SECTION ("Drive at 24 dB with mix 0 % in every band")
        {
            SatRig rig (48000.0, 256, 2, minimumOversampling);
            threeBands (rig.p());
            for (int b = 0; b < 3; ++b)
            {
                rig.band (b).driveDb = 24.0f;
                rig.band (b).mix = 0.0f;
                rig.band (b).feedback = 1.0f;
            }
            CHECK (identical (rig.run (input), delayed (input, rig.latency())));
        }

        SECTION ("Negative dynamics with the drive at 0, and bypassed bands")
        {
            SatRig rig (48000.0, 256, 2, minimumOversampling);
            threeBands (rig.p());
            rig.band (0).dynamics = -1.0f;
            rig.band (1).driveDb = 12.0f;
            rig.band (1).bypassed = true;
            CHECK (identical (rig.run (input), delayed (input, rig.latency())));
        }
    }
}

TEST_CASE ("Saturation module: the drive is level-compensated", "[sat][module][phase3]")
{
    // A 1 kHz sine at −18 dBFS RMS keeps its level (±1.5 dB, the colour of some styles) at any drive.
    constexpr double fs = 48000.0;
    const auto amplitude = (float) (std::sqrt (2.0) * std::pow (10.0, -18.0 / 20.0));
    const auto input = makeSine (2, 24000, 1000.0, fs, amplitude);

    for (int s = 0; s < dsp::sat::numStyles; ++s)
    {
        for (const auto drive : { 6.0f, 12.0f, 24.0f })
        {
            INFO ("style " << s << ", drive " << drive);
            SatRig rig (fs, 256, 2, 1);
            rig.band (0).style = (Style) s;
            rig.band (0).driveDb = drive;
            const auto output = rig.run (input);
            const auto levelDb = measure::toDb (rmsOf (output, 0, 12000, 24000) / rmsOf (input, 0, 12000, 24000));
            CHECK (std::abs (levelDb) < 1.5);
        }
    }
}

TEST_CASE ("Saturation module: feedback at 100 % never runs away and dies out after the music", "[sat][module][feedback][phase3]")
{
    constexpr double fs = 48000.0;
    const auto playing = (int) (2.0 * fs);
    auto input = makeNoise (2, (int) (4.0 * fs), 0.5f, 9);
    for (int ch = 0; ch < 2; ++ch)
        for (int i = playing; i < input.getNumSamples(); ++i)
            input.setSample (ch, i, 0.0f);

    for (const auto style : { Style::tapeSaturated, Style::tubeSaturated, Style::softSubtle, Style::clipperHard, Style::ampCrunch })
    {
        for (const auto hz : { 20.0f, 1000.0f, 20000.0f })
        {
            for (const auto drive : { 0.0f, 12.0f, 24.0f })
            {
                INFO ("style " << (int) style << ", " << hz << " Hz, drive " << drive);
                SatRig rig (fs, 256, 2, 1);
                rig.band (0).style = style;
                rig.band (0).driveDb = drive;
                rig.band (0).feedback = 1.0f;
                rig.band (0).feedbackHz = hz;
                const auto output = rig.run (input);

                // Bounded (the safety clipper after the chain is only a net) …
                const auto peak = peakOf (output, 0, output.getNumSamples());
                CHECK (std::isfinite (peak));
                CHECK (peak < 4.0f);
                // … and silent less than a second after the input stops.
                const auto stop = playing + rig.latency();
                CHECK (peakOf (output, stop + (int) fs, output.getNumSamples()) < 1.0e-4f);
            }
        }
    }
}

TEST_CASE ("Saturation module: feedback resonates at its frequency", "[sat][module][feedback][phase3]")
{
    // Noise through one band: with feedback, the region around Frec. FB grows.
    constexpr double fs = 48000.0;
    const auto input = makeNoise (1, (int) fs, 0.1f, 4);

    const auto bandLevel = [&] (float feedback)
    {
        SatRig rig (fs, 256, 1, 1);
        rig.band (0).style = Style::softSmooth;
        rig.band (0).driveDb = 6.0f;
        rig.band (0).feedback = feedback;
        rig.band (0).feedbackHz = 2000.0f;
        const auto output = rig.run (input);
        // Energy near 2 kHz (a narrow band-pass of the output).
        dsp::eq::SvfCascade probe;
        dsp::eq::BandSettings s;
        s.type = dsp::eq::FilterType::bandPass;
        s.frequency = 2000.0;
        s.q = 8.0;
        probe.setCoefficients (dsp::eq::designBand (s, fs));
        double sum = 0.0;
        for (int i = 0; i < output.getNumSamples(); ++i)
        {
            const auto y = probe.processSample (output.getSample (0, i));
            if (i > output.getNumSamples() / 2)
                sum += (double) y * y;
        }
        return 10.0 * std::log10 (sum);
    };

    CHECK (bandLevel (0.6f) > bandLevel (0.0f) + 3.0);
    CHECK (bandLevel (1.0f) > bandLevel (0.6f));
}

TEST_CASE ("Saturation module: aliasing with oversampling stays below the thresholds", "[sat][module][aliasing][phase3]")
{
    // A tone on an exact bin (≈ 4.3 kHz at 48 kHz, −6 dBFS), driven hard. Without oversampling the
    // harmonics above Nyquist fold back; with the module's 8x they are filtered before the
    // decimation. Thresholds measured with margin (docs/dsp/saturacion.md, §9).
    constexpr double fs = 48000.0;
    constexpr int fftSize = 1 << 15;
    constexpr int bin = 2931; // odd: no alias lands on a harmonic bin
    const auto hz = measure::binFrequency (bin, fftSize, fs);

    const auto aliasingDb = [&] (Style style, float drive, int oversampling)
    {
        SatRig rig (fs, 512, 1, 0);
        rig.p().oversamplingIndex = oversampling;
        rig.band (0).style = style;
        rig.band (0).driveDb = drive;
        const auto settle = 8192;
        const auto input = makeSine (1, settle + fftSize, hz, fs, 0.5f);
        const auto output = rig.run (input);
        return measure::analyseHarmonics (output.getReadPointer (0) + settle, fftSize, bin).otherDb();
    };

    struct Case
    {
        Style style;
        float drive;
        double maxAt8x;
    };
    // The asymmetric curves (tube, amp) also mix the oversampler's residual images (−90 dB)
    // with the tone; those products are what limits them.
    const Case cases[] { { Style::tapeSaturated, 18.0f, -80.0 },    { Style::tubeWarm, 18.0f, -55.0 },
                         { Style::transformerThick, 18.0f, -80.0 }, { Style::softSubtle, 18.0f, -80.0 },
                         { Style::softStrong, 18.0f, -80.0 },       { Style::clipperSoft, 18.0f, -75.0 },
                         { Style::clipperHard, 12.0f, -65.0 },      { Style::ampCrunch, 18.0f, -55.0 } };

    for (const auto& c : cases)
    {
        const auto plain = aliasingDb (c.style, c.drive, 0);
        const auto oversampled = aliasingDb (c.style, c.drive, 3);
        INFO ("style " << (int) c.style << ": " << plain << " dB without oversampling, " << oversampled << " dB at 8x");
        CHECK (oversampled < c.maxAt8x);
        CHECK (oversampled < plain - 25.0);
    }
}

TEST_CASE ("Saturation module: solo and bypass per band", "[sat][module][solo][phase3]")
{
    constexpr double fs = 48000.0;
    const auto n = (int) fs;
    // Three tones, one in the middle of each band.
    juce::AudioBuffer<float> input (1, n);
    for (int i = 0; i < n; ++i)
        input.setSample (0, i, 0.1f * (float) (std::sin (twoPi * 80.0 * i / fs) + std::sin (twoPi * 1000.0 * i / fs)
                                                + std::sin (twoPi * 9000.0 * i / fs)));

    const auto tones = [&] (const juce::AudioBuffer<float>& out)
    {
        return std::array<double, 3> { measure::toDb (toneAmplitude (out, 0, n / 2, n, 80.0, fs) / 0.1),
                                       measure::toDb (toneAmplitude (out, 0, n / 2, n, 1000.0, fs) / 0.1),
                                       measure::toDb (toneAmplitude (out, 0, n / 2, n, 9000.0, fs) / 0.1) };
    };

    // What each band lets through of its own tone (LR4: 1/(1 + (f/fc)^4) per side).
    const auto lr4Low = [] (double f, double fc) { return measure::toDb (1.0 / (1.0 + std::pow (f / fc, 4.0))); };
    const auto lr4High = [] (double f, double fc) { return measure::toDb (1.0 / (1.0 + std::pow (fc / f, 4.0))); };

    SECTION ("Solo one band: only its region is heard")
    {
        SatRig rig (fs, 256, 1, 1);
        threeBands (rig.p());
        rig.p().soloMask = 1u << 1;
        const auto t = tones (rig.run (input));
        CHECK (t[1] == Catch::Approx (lr4High (1000.0, 300.0) + lr4Low (1000.0, 3000.0)).margin (0.02));
        CHECK (t[0] < -30.0);
        CHECK (t[2] < -30.0);
    }

    SECTION ("Solo several bands at once")
    {
        SatRig rig (fs, 256, 1, 1);
        threeBands (rig.p());
        rig.p().soloMask = (1u << 0) | (1u << 2);
        const auto t = tones (rig.run (input));
        CHECK (t[0] == Catch::Approx (lr4Low (80.0, 300.0)).margin (0.02));
        CHECK (t[2] == Catch::Approx (lr4High (9000.0, 3000.0)).margin (0.02));
        CHECK (t[1] < -30.0);
    }

    SECTION ("Solo of a band that does not exist is ignored")
    {
        SatRig rig (fs, 256, 1, 1);
        threeBands (rig.p());
        rig.p().soloMask = 1u << 4;
        CHECK (identical (rig.run (input), delayed (input, rig.latency())));
    }

    SECTION ("Bypass: the band plays its part of the input, unprocessed")
    {
        const auto thdOf1k = [&] (bool bypassMiddle)
        {
            SatRig rig (fs, 256, 1, 1);
            threeBands (rig.p());
            for (int b = 0; b < 3; ++b)
            {
                rig.band (b).style = Style::clipperHard;
                rig.band (b).driveDb = 24.0f;
            }
            rig.band (1).bypassed = bypassMiddle;
            constexpr int fftSize = 1 << 14;
            constexpr int bin = 341; // ≈ 1 kHz
            const auto sine = makeSine (1, 8192 + fftSize, measure::binFrequency (bin, fftSize, fs), fs, 0.25f);
            const auto out = rig.run (sine);
            return measure::analyseHarmonics (out.getReadPointer (0) + 8192, fftSize, bin).thd;
        };
        CHECK (thdOf1k (false) > 0.1);
        CHECK (thdOf1k (true) < 0.01);
    }
}

TEST_CASE ("Saturation module: mix, level and tone", "[sat][module][phase3]")
{
    constexpr double fs = 48000.0;

    SECTION ("Level moves the band, at drive 0")
    {
        SatRig rig (fs, 256, 1, 1);
        rig.band (0).levelDb = -6.0f;
        const auto input = makeSine (1, 24000, 1000.0, fs, 0.25f);
        const auto out = rig.run (input);
        CHECK (measure::toDb (rmsOf (out, 0, 12000, 24000) / rmsOf (input, 0, 12000, 24000)) == Catch::Approx (-6.0).margin (0.01));
    }

    SECTION ("Mix blends the saturated band with the clean one")
    {
        const auto thdAt = [&] (float mix)
        {
            SatRig rig (fs, 256, 1, 1);
            rig.band (0).style = Style::clipperHard;
            rig.band (0).driveDb = 18.0f;
            rig.band (0).mix = mix;
            constexpr int fftSize = 1 << 14;
            const auto sine = makeSine (1, 8192 + fftSize, measure::binFrequency (341, fftSize, fs), fs, 0.25f);
            const auto out = rig.run (sine);
            return measure::analyseHarmonics (out.getReadPointer (0) + 8192, fftSize, 341).thd;
        };
        const auto full = thdAt (1.0f), half = thdAt (0.5f);
        CHECK (half < full);
        CHECK (half > 0.2 * full);
    }

    SECTION ("Tone after the saturation: low shelf, mid bell, high shelf, presence")
    {
        struct ToneCase
        {
            int index;
            double atHz;
            double expectAtLeastDb;
            double flatHz;
        };
        const ToneCase cases[] { { 0, 30.0, 5.0, 3000.0 }, { 1, 1000.0, 5.9, 20000.0 }, { 2, 18000.0, 4.5, 300.0 }, { 3, 4000.0, 5.9, 100.0 } };
        for (const auto& c : cases)
        {
            INFO ("tone " << c.index);
            SatRig rig (fs, 256, 1, 0);
            rig.band (0).toneDb[(size_t) c.index] = 6.0f;
            juce::AudioBuffer<float> silence (1, 4096); // engages the wet path (pre-roll and fade in)
            silence.clear();
            rig.run (silence);
            const auto latency = rig.latency();
            const auto response = measure::impulseResponse ([&] (const juce::AudioBuffer<float>& in) { return rig.run (in); },
                                                            1 << 14, 1, 0, latency);
            CHECK (measure::magnitudeDbAt (response, c.atHz, fs) > c.expectAtLeastDb);
            CHECK (measure::magnitudeDbAt (response, c.atHz, fs) < 6.1);
            CHECK (std::abs (measure::magnitudeDbAt (response, c.flatHz, fs)) < 0.5);
        }
    }
}

TEST_CASE ("Saturation module: dynamics moves the drive with the level", "[sat][module][dynamics][phase3]")
{
    // A loud passage (−6 dBFS) through Cinta saturada at 6 dB of drive: positive Dynamics adds
    // drive there (dirtier), negative takes it away (cleaner).
    constexpr double fs = 48000.0;
    constexpr int fftSize = 1 << 14;
    constexpr int bin = 341;

    const auto thdWith = [&] (float dynamics)
    {
        SatRig rig (fs, 256, 1, 1);
        rig.band (0).style = Style::tapeSaturated;
        rig.band (0).driveDb = 6.0f;
        rig.band (0).dynamics = dynamics;
        const auto sine = makeSine (1, 8192 + fftSize, measure::binFrequency (bin, fftSize, fs), fs, 0.5f);
        const auto out = rig.run (sine);
        return measure::analyseHarmonics (out.getReadPointer (0) + 8192, fftSize, bin).thd;
    };

    const auto neutral = thdWith (0.0f);
    CHECK (thdWith (1.0f) > 2.0 * neutral);
    CHECK (thdWith (-1.0f) < 0.5 * neutral);
}

TEST_CASE ("Saturation module: changes while playing do not click", "[sat][module][clicks][phase3]")
{
    constexpr double fs = 48000.0;
    const auto n = (int) (1.5 * fs);
    const auto input = makeSine (2, n, 150.0, fs, 0.25f);

    const auto score = [&] (const std::function<void (SatRig&, int)>& change)
    {
        SatRig rig (fs, 256, 2, 1);
        rig.band (0).style = Style::tapeWarm;
        rig.band (0).driveDb = 3.0f;
        const auto out = rig.run (input, [&] (int start) { change (rig, start); });
        return measure::clickScore (out.getReadPointer (0), out.getNumSamples(), fs, (int) (0.2 * fs));
    };

    const auto reference = score ([] (SatRig&, int) {});
    INFO ("reference " << reference);

    SECTION ("Adding and removing bands")
    {
        const auto s = score ([] (SatRig& rig, int start)
                              {
                                  rig.p().numBands = start < (int) (0.5 * fs) ? 1 : start < (int) fs ? 3 : 2;
                                  rig.p().crossovers = { 300.0f, 3000.0f, 6000.0f, 10000.0f, 15000.0f };
                                  for (int b = 0; b < 3; ++b)
                                      rig.band (b) = rig.band (0);
                              });
        CHECK (s < reference + 2.0e-3);
    }

    SECTION ("Changing the slope")
    {
        const auto s = score ([] (SatRig& rig, int start)
                              {
                                  threeBands (rig.p());
                                  rig.band (1) = rig.band (2) = rig.band (0);
                                  // One crossover at a time, as from its slope button.
                                  rig.p().slopeIndices[(size_t) ((start / 24000) % 2)] = (start / 12000) % 4;
                              });
        CHECK (s < reference + 2.0e-3);
    }

    SECTION ("Moving a crossover across the tone")
    {
        const auto s = score ([] (SatRig& rig, int start)
                              {
                                  rig.p().numBands = 2;
                                  rig.band (1) = rig.band (0);
                                  rig.band (1).driveDb = 12.0f;
                                  rig.p().crossovers[0] = (float) (40.0 * std::pow (20.0, std::abs (std::sin (start / 20000.0))));
                              });
        CHECK (s < reference + 2.0e-3);
    }

    SECTION ("Style, drive, bypass and solo")
    {
        const auto s = score ([] (SatRig& rig, int start)
                              {
                                  const auto step = start / 6000;
                                  rig.band (0).style = (Style) (step % dsp::sat::numStyles);
                                  rig.band (0).driveDb = (float) (step % 3) * 4.0f;
                                  rig.band (0).bypassed = step % 5 == 4;
                                  rig.p().numBands = 2;
                                  rig.p().crossovers[0] = 1000.0f;
                                  rig.p().soloMask = step % 4 == 3 ? 1u : 0u;
                              });
        CHECK (s < reference + 2.0e-3);
    }
}

TEST_CASE ("Saturation module: mono, every sample rate and odd block sizes", "[sat][module][phase3]")
{
    for (const auto rate : allSampleRates)
    {
        INFO ("rate " << rate);
        for (const auto channels : { 1, 2 })
        {
            SatRig rig (rate, 333, channels, 1);
            threeBands (rig.p());
            rig.band (1).driveDb = 12.0f;
            rig.band (2).feedback = 0.8f;
            const auto input = makeNoise (channels, 20000, 0.8f, 2);
            const auto out = rig.run (input);
            const auto peak = peakOf (out, 0, out.getNumSamples());
            CHECK (std::isfinite (peak));
            CHECK (peak < 4.0f);
            CHECK (peak > 0.1f);
        }
    }
}

TEST_CASE ("Saturation module: processing does not allocate", "[sat][module][realtime][phase3]")
{
    SatRig rig (48000.0, 512, 2, 1);
    const auto input = makeNoise (2, 512, 0.5f, 3);
    juce::AudioBuffer<float> buffer (2, 512);

    // Warm up once, then every kind of change under the counter.
    rig.band (0).driveDb = 6.0f;
    buffer.makeCopyOf (input);
    rig.module.setParameters (rig.parameters);
    rig.module.process (juce::dsp::AudioBlock<float> (buffer), nullptr);

    ScopedAllocationCounter counter;
    for (int round = 0; round < 60; ++round)
    {
        rig.p().numBands = 1 + round % 6;
        rig.p().slopeIndices = { round % 4, (round + 1) % 4, (round + 2) % 4, round % 4, (round + 3) % 4 };
        rig.p().oversamplingIndex = round % 4;
        rig.p().soloMask = round % 7 == 0 ? 2u : 0u;
        for (int b = 0; b < sat::maxBands; ++b)
        {
            rig.band (b).style = (Style) ((round + b) % dsp::sat::numStyles);
            rig.band (b).driveDb = (float) ((round * 5 + b) % 25);
            rig.band (b).feedback = (round % 3) * 0.4f;
            rig.band (b).dynamics = (round % 5 - 2) * 0.5f;
            rig.band (b).toneDb = { 3.0f, -2.0f, 1.0f, (float) (round % 4) };
        }
        buffer.makeCopyOf (input, true);
        rig.module.setParameters (rig.parameters);
        rig.module.process (juce::dsp::AudioBlock<float> (buffer), nullptr);
    }
    CHECK (counter.getCount() == 0);
}
