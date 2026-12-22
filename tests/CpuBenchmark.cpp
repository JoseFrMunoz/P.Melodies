// SPDX-License-Identifier: AGPL-3.0-or-later
// Copyright (C) 2026 JoseFrMunoz
// This file is part of P.Melodies. See LICENSE for the full license text.
//
// CPU measurement (hidden test, run with: Tests "[.cpu]"). It reports how much of one core the
// plugin needs to keep up in real time; it does not fail on a number yet. CI runs it on Windows
// and adds the table to the run summary, so the cost of every phase is visible as it grows. In
// phase 6 it becomes a check against the documented budget.
//
// If PM_CPU_REPORT names a file, the table is appended to it in Markdown.

#include "ModulationHelpers.h"
#include "TestHelpers.h"

#include "core/Parameters.h"

#include <catch2/catch_test_macros.hpp>

#include <chrono>
#include <cstdlib>
#include <fstream>
#include <iomanip>
#include <iostream>
#include <sstream>
#include <string>

using namespace pm;
using namespace pmtest;

namespace
{
constexpr double sampleRate = 48000.0;
constexpr int blockSize = 512;
constexpr double secondsOfAudio = 5.0;
constexpr int runs = 3;

struct CpuResult
{
    std::string name;
    double percentOfRealTime = 0.0;
    double microsecondsPerBlock = 0.0;
};

/** Times processOneBlock() over secondsOfAudio of audio: best of `runs`, after a warm-up second. */
template <typename ProcessOneBlock>
CpuResult measure (std::string name, ProcessOneBlock&& processOneBlock)
{
    const auto numBlocks = (int) (secondsOfAudio * sampleRate / blockSize);
    for (int i = 0; i < (int) (sampleRate / blockSize); ++i)
        processOneBlock();

    double best = 1.0e30;
    for (int run = 0; run < runs; ++run)
    {
        const auto start = std::chrono::steady_clock::now();
        for (int i = 0; i < numBlocks; ++i)
            processOneBlock();
        const std::chrono::duration<double> elapsed = std::chrono::steady_clock::now() - start;
        best = std::min (best, elapsed.count());
    }

    CpuResult result;
    result.name = std::move (name);
    result.percentOfRealTime = 100.0 * best / (numBlocks * blockSize / sampleRate);
    result.microsecondsPerBlock = 1.0e6 * best / numBlocks;
    return result;
}

/** Fills the first `channels` channels of `io` with fresh noise from `source` (cheap, but not free). */
void refill (juce::AudioBuffer<float>& io, const juce::AudioBuffer<float>& source, int channels)
{
    for (int ch = 0; ch < channels; ++ch)
        io.copyFrom (ch, 0, source, ch % source.getNumChannels(), 0, blockSize);
}

/** Plugin with the EQ at full load: eight bands (two 96 dB/oct cuts), all Warm. */
void loadEq (PMelodiesProcessor& processor)
{
    using param::EqField;
    for (int b = 0; b < eq::numBands; ++b)
    {
        setParameter (processor, param::eqBandId (b, EqField::character), 2.0f);
        setParameter (processor, param::eqBandId (b, EqField::active), 1.0f);
        setParameter (processor, param::eqBandId (b, EqField::type), (float) (b == 0 ? 3 : b == 7 ? 4 : 0));
        setParameter (processor, param::eqBandId (b, EqField::slope), 7.0f);
        setParameter (processor, param::eqBandId (b, EqField::gain), b % 2 == 0 ? 4.0f : -4.0f);
    }
}

CpuResult measurePlugin (const std::string& name, bool offline, bool fullEq = false, bool automateEq = false)
{
    PMelodiesProcessor processor;
    prepareProcessor (processor, sampleRate, blockSize, 2);
    processor.setNonRealtime (offline);
    if (fullEq)
        loadEq (processor);
    int block = 0;

    const auto noise = makeNoise (2, blockSize, 0.5f);
    juce::AudioBuffer<float> io (4, blockSize); // main stereo + stereo sidechain
    juce::MidiBuffer midi;
    return measure (name, [&]
    {
        refill (io, noise, 4);
        if (automateEq) // every band's frequency moves every block, like dense automation
            for (int b = 0; b < eq::numBands; ++b)
                setParameter (processor, param::eqBandId (b, param::EqField::frequency),
                              (float) (100.0 * std::pow (2.0, b + std::sin (0.05 * ++block))));
        processor.processBlock (io, midi);
    });
}

/** The compressor working on noise (−20 dB threshold), with the given style and sidechain load. */
CpuResult measureCompressor (const std::string& name, int globalQuality, int style, int oversampling, bool fullSidechainEq,
                             bool externalWithLookahead, float thresholdDb = -20.0f)
{
    PMelodiesProcessor processor;
    prepareProcessor (processor, sampleRate, blockSize, 2);
    setParameter (processor, param::id::qualityRealtime, (float) globalQuality);
    setParameter (processor, param::id::compThreshold, thresholdDb);
    setParameter (processor, param::id::compStyle, (float) style);
    setParameter (processor, param::id::compOversampling, (float) oversampling);
    if (fullSidechainEq)
    {
        setParameter (processor, param::id::compScHpSlope, 7.0f); // 96 dB/oct
        setParameter (processor, param::id::compScLpFreq, 8000.0f);
        setParameter (processor, param::id::compScLpSlope, 7.0f);
        setParameter (processor, param::id::compScBellGain, 6.0f);
    }
    if (externalWithLookahead)
    {
        setParameter (processor, param::id::compSidechain, 1.0f);
        setParameter (processor, param::id::compLookahead, 10.0f);
    }

    const auto noise = makeNoise (2, blockSize, 0.5f);
    juce::AudioBuffer<float> io (4, blockSize); // main stereo + stereo sidechain
    juce::MidiBuffer midi;
    return measure (name, [&]
    {
        refill (io, noise, 4);
        processor.processBlock (io, midi);
    });
}

/**
    The saturation working on noise with n bands, each with drive (and, when `everything`, also
    feedback, dynamics and the four tone filters). The rest of the plugin at its defaults.
*/
CpuResult measureSaturation (const std::string& name, int globalQuality, int bands, int slope, bool everything, int oversampling = 0,
                             bool modulated = false)
{
    PMelodiesProcessor processor;
    prepareProcessor (processor, sampleRate, blockSize, 2);
    setParameter (processor, param::id::qualityRealtime, (float) globalQuality);
    setParameter (processor, param::id::satBands, (float) (bands - 1));
    setParameter (processor, param::id::satOversampling, (float) oversampling);
    for (int j = 0; j < bands - 1; ++j)
    {
        setParameter (processor, param::satCrossoverId (j + 1), (float) (80.0 * std::pow (2.5, j)));
        setParameter (processor, param::satCrossoverSlopeId (j + 1), (float) slope);
    }
    for (int b = 0; b < bands; ++b)
    {
        using param::SatField;
        const auto set = [&] (SatField field, float value) { setParameter (processor, param::satBandId (b, field), value); };
        set (SatField::style, (float) ((b * 3 + 1) % dsp::sat::numStyles));
        set (SatField::drive, 6.0f + (float) b);
        if (everything)
        {
            set (SatField::feedback, 40.0f);
            set (SatField::dynamics, 50.0f);
            set (SatField::low, 2.0f);
            set (SatField::mid, -1.0f);
            set (SatField::high, 1.5f);
            set (SatField::presence, 1.0f);
        }
    }

    if (modulated)
        processor.getSatModulation().set (fullModulation (bands, true));

    const auto noise = makeNoise (4, blockSize, 0.5f);
    juce::AudioBuffer<float> io (modulated ? 4 : 2, blockSize); // with the sidechain when modulated
    juce::MidiBuffer midi;
    return measure (name, [&]
    {
        refill (io, noise, io.getNumChannels());
        processor.processBlock (io, midi);
    });
}

/** Four active test modules: what the oversampling infrastructure costs before any real DSP. */
CpuResult measureOversampledChain (const std::string& name, int factorIndex)
{
    TestModule::Settings active;
    active.gain = 0.9f;
    active.clipLevel = 0.8f;
    active.lowpassHz = 8000.0;
    active.usesOversampling = true;
    std::array<TestModule::Settings, numModules> settings { active, active, active, active };

    EngineParameters parameters;
    parameters.offlineOversamplingIndex = factorIndex;

    AudioEngine engine (testFactory (settings));
    engine.prepare (sampleRate, blockSize, 2, parameters);

    const auto noise = makeNoise (2, blockSize, 0.5f);
    juce::AudioBuffer<float> io (2, blockSize);
    return measure (name, [&]
    {
        refill (io, noise, 2);
        engine.process (io, nullptr, parameters, true);
    });
}

std::string formatTable (const std::vector<CpuResult>& results)
{
    std::ostringstream out;
    out << "### CPU: " << juce::SystemStats::getCpuModel().toStdString() << " ("
        << juce::SystemStats::getNumCpus() << " threads)\n\n"
        << "One instance, stereo, " << (int) sampleRate << " Hz, " << blockSize
        << "-sample blocks. Best of " << runs << " runs; shared CI machines vary from run to run.\n\n"
        << "| Case | % of one core in real time | µs per block |\n"
        << "|---|---:|---:|\n"
        << std::fixed;
    for (const auto& r : results)
        out << "| " << r.name << " | " << std::setprecision (2) << r.percentOfRealTime << " | "
            << std::setprecision (1) << r.microsecondsPerBlock << " |\n";
    return out.str();
}
} // namespace

TEST_CASE ("CPU use of the plugin and of the oversampling infrastructure", "[.cpu]")
{
    std::vector<CpuResult> results;
    results.push_back (measurePlugin ("Plugin, default settings, playing", false));
    results.push_back (measurePlugin ("Plugin, default settings, exporting", true));
    results.push_back (measurePlugin ("Plugin, EQ with 8 bands (two 96 dB/oct cuts) and Warm", false, true));
    results.push_back (measurePlugin ("Same, every band's frequency automated every block", false, true, true));
    results.push_back (measureCompressor ("Compressor at its defaults (standby at 0 dB), 2x (default playing quality)", 1, 0, 0, false, false, 0.0f));
    results.push_back (measureCompressor ("Compressor, Clean, no oversampling", 0, 0, 0, false, false));
    results.push_back (measureCompressor ("Compressor, Bus, full sidechain EQ, 2x (default playing quality)", 1, 5, 0, true, false));
    results.push_back (measureCompressor ("Compressor, Opto, external sidechain, lookahead, 4x", 1, 2, 2, true, true));
    results.push_back (measureSaturation ("Saturation, 1 band (Cinta) with drive, 2x (default playing quality)", 1, 1, 2, false));
    results.push_back (measureSaturation ("Saturation, 3 bands at 24 dB/oct with drive, 2x", 1, 3, 2, false));
    results.push_back (measureSaturation ("Saturation, 6 bands at 48 dB/oct with drive, feedback, dynamics and tone, 2x", 1, 6, 3, true));
    results.push_back (measureSaturation ("Same, with the saturation's own 8x", 1, 6, 3, true, 3));
    results.push_back (measureSaturation ("Same at 2x, with 4 followers, 4 generators and the 32 slots (sidechain too)", 1, 6, 3, true, 0, true));
    results.push_back (measureSaturation ("Same modulation, with the saturation's own 8x", 1, 6, 3, true, 3, true));
    results.push_back (measureOversampledChain ("4 active modules at 2x (default playing quality)", 1));
    results.push_back (measureOversampledChain ("4 active modules at 8x (default export quality)", 3));
    results.push_back (measureOversampledChain ("4 active modules at 16x (maximum quality)", 4));

    const auto table = formatTable (results);
    std::cout << table << std::endl;

    if (const auto* path = std::getenv ("PM_CPU_REPORT"); path != nullptr && *path != '\0')
    {
        std::ofstream file (path, std::ios::app);
        file << table << "\n";
    }

    for (const auto& r : results)
    {
        INFO (r.name);
        CHECK (r.percentOfRealTime > 0.0);
        CHECK (std::isfinite (r.percentOfRealTime));
    }
}
