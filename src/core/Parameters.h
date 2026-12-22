// SPDX-License-Identifier: AGPL-3.0-or-later
// Copyright (C) 2026 JoseFrMunoz
// This file is part of P.Melodies. See LICENSE for the full license text.

#pragma once

#include "core/AudioEngine.h"

#include <juce_audio_processors/juce_audio_processors.h>

#include <array>
#include <atomic>

namespace pm::param
{

/** Parameter IDs. They are stored in projects and presets: never rename them. */
namespace id
{
inline constexpr const char* inputGain = "inputGain";
inline constexpr const char* outputGain = "outputGain";
inline constexpr const char* mix = "mix";
inline constexpr const char* compare = "compare";
inline constexpr const char* clipperEnabled = "clipperEnabled";
inline constexpr const char* clipperCeiling = "clipperCeiling";
inline constexpr const char* qualityRealtime = "qualityRealtime";
inline constexpr const char* qualityOffline = "qualityOffline";
inline constexpr const char* eqEnabled = "eqEnabled";
inline constexpr const char* compressorEnabled = "compressorEnabled";
inline constexpr const char* saturationEnabled = "saturationEnabled";
inline constexpr const char* distortionEnabled = "distortionEnabled";
inline constexpr const char* bypass = "bypass";

/** Global EQ character until 2026-12-22, now one per band (EqField::character). Only read to migrate old states. */
inline constexpr const char* legacyEqCharacter = "eqCharacter";

// Compressor (§5).
inline constexpr const char* compStyle = "compStyle";
inline constexpr const char* compThreshold = "compThreshold";
inline constexpr const char* compRatio = "compRatio";
inline constexpr const char* compKnee = "compKnee";
inline constexpr const char* compRange = "compRange";
inline constexpr const char* compAttack = "compAttack";
inline constexpr const char* compRelease = "compRelease";
inline constexpr const char* compAutoRelease = "compAutoRelease";
inline constexpr const char* compLookahead = "compLookahead";
inline constexpr const char* compHold = "compHold";
inline constexpr const char* compMakeup = "compMakeup";
inline constexpr const char* compAutoGain = "compAutoGain";
inline constexpr const char* compMix = "compMix";
inline constexpr const char* compSidechain = "compSidechain";
inline constexpr const char* compOversampling = "compOversampling";
inline constexpr const char* compScHpOn = "compScHpOn";
inline constexpr const char* compScHpFreq = "compScHpFreq";
inline constexpr const char* compScHpSlope = "compScHpSlope";
inline constexpr const char* compScLpOn = "compScLpOn";
inline constexpr const char* compScLpFreq = "compScLpFreq";
inline constexpr const char* compScLpSlope = "compScLpSlope";
inline constexpr const char* compScBellOn = "compScBellOn";
inline constexpr const char* compScBellFreq = "compScBellFreq";
inline constexpr const char* compScBellGain = "compScBellGain";
inline constexpr const char* compScBellQ = "compScBellQ";

// Multiband saturation (§6): band count, oversampling, the crossovers "satX1" … "satX5" and
// their slopes "satX1Slope" … "satX5Slope". The band fields are satBandId().
inline constexpr const char* satBands = "satBands";
inline constexpr const char* satOversampling = "satOversampling";

// Distortion (§7).
inline constexpr const char* distType = "distType";
inline constexpr const char* distPreHp = "distPreHp";
inline constexpr const char* distPreLp = "distPreLp";
inline constexpr const char* distDrive = "distDrive";
inline constexpr const char* distTone = "distTone";
inline constexpr const char* distMix = "distMix";
inline constexpr const char* distOutput = "distOutput";
inline constexpr const char* distBits = "distBits";
inline constexpr const char* distRate = "distRate";
inline constexpr const char* distOversampling = "distOversampling";
} // namespace id

/** Every distortion parameter ID, in the order of the parameter list. */
juce::StringArray distortionIds();

/** Every compressor parameter ID, in the order of the parameter list. */
juce::StringArray compressorIds();

/** Crossover between bands n and n + 1 (n from 1 to 5): "satX<n>". */
juce::String satCrossoverId (int crossover);

/** Slope of crossover n (n from 1 to 5): "satX<n>Slope" (P.P.'s review of phase 3, 2026-12-21). */
juce::String satCrossoverSlopeId (int crossover);

/** Fields of a saturation band. The IDs are "satB<n><Field>" with n from 1 to 6, e.g. "satB2Drive". */
enum class SatField
{
    style,
    drive,
    mix,
    feedback,
    feedbackFrequency,
    dynamics,
    low,
    mid,
    high,
    presence,
    level,
    bypass
};

inline constexpr int numSatFields = 12;

juce::String satBandId (int band, SatField field);

/** Every saturation parameter ID, in the order of the parameter list. */
juce::StringArray saturationIds();

/** Fields of an EQ band. The IDs are "eqB<n><Field>" with n from 1 to 8, e.g. "eqB3Freq". */
enum class EqField
{
    active,
    type,
    frequency,
    gain,
    q,
    slope,
    bypass,
    character
};

juce::String eqBandId (int band, EqField field);

/** Default frequency of each band slot (only used until the band is created). */
inline constexpr std::array<float, eq::numBands> eqDefaultFrequencies { 50.0f, 120.0f, 300.0f, 700.0f,
                                                                        1500.0f, 3500.0f, 8000.0f, 14000.0f };

juce::StringArray eqTypeNames();
juce::StringArray eqSlopeNames();
juce::StringArray eqCharacterNames();
juce::StringArray compStyleNames();
juce::StringArray compSidechainNames();       // Interno, Externo
juce::StringArray compOversamplingNames();    // Off, 2x, 4x
juce::StringArray satStyleNames();            // "Cinta cálida"… in the order of dsp::sat::Style
juce::StringArray satBandCountNames();        // 1 … 6
juce::StringArray satSlopeNames();            // 6 dB/oct … 48 dB/oct
juce::StringArray satOversamplingNames();     // Off, 2x, 4x, 8x
juce::StringArray distModeNames();            // "Hard clip"… in the order of dsp::dist::Mode
juce::StringArray distOversamplingNames();    // Off, 2x, 4x, 8x

/**
    Ratio knob: 1:1 to 100:1 on a logarithmic scale with 4:1 near the middle, then ∞:1 at the very
    end (stored as dsp::comp::infiniteRatio).
*/
juce::NormalisableRange<float> compRatioRange();

/** Version hint given to every parameter (JUCE uses it for AU/VST3 parameter ordering). */
inline constexpr int versionHint = 1;

const char* moduleEnabledId (ModuleId moduleId) noexcept;

/** IDs that presets and A/B do not touch (§12: quality, clipper, bypass and comparison belong to the project). */
bool isExcludedFromPresets (const juce::String& parameterId);

/**
    States and sounds saved before 2026-12-22 had one character for the whole EQ
    (id::legacyEqCharacter). It becomes the character of every band that exists (eqB<n>On), unless
    the band already has one, and the old entry is removed. `parent` holds one child per parameter
    with the id and value in `idProperty` and `valueProperty` (a project state or a sound).
*/
void migrateLegacyEqCharacter (juce::ValueTree& parent, const juce::Identifier& idProperty, const juce::Identifier& valueProperty);

/** Quality choices → oversampling factor index (0 = 1x … 4 = 16x). */
inline constexpr std::array<int, 3> realtimeQualityFactorIndex { 0, 1, 2 }; // Off, 2x, 4x
inline constexpr std::array<int, 4> offlineQualityFactorIndex { 1, 2, 3, 4 }; // 2x, 4x, 8x, 16x
inline constexpr int defaultRealtimeQualityChoice = 1; // 2x
inline constexpr int defaultOfflineQualityChoice = 2;  // 8x

juce::StringArray realtimeQualityChoices();
juce::StringArray offlineQualityChoices();

juce::AudioProcessorValueTreeState::ParameterLayout createLayout();

/** Cached raw-value pointers for lock-free reads on the audio thread. */
class ParameterReader
{
public:
    explicit ParameterReader (juce::AudioProcessorValueTreeState& state);

    EngineParameters read() const noexcept;

private:
    std::atomic<float>* inputGain = nullptr;
    std::atomic<float>* outputGain = nullptr;
    std::atomic<float>* mix = nullptr;
    std::atomic<float>* compare = nullptr;
    std::atomic<float>* clipperEnabled = nullptr;
    std::atomic<float>* clipperCeiling = nullptr;
    std::atomic<float>* qualityRealtime = nullptr;
    std::atomic<float>* qualityOffline = nullptr;
    std::array<std::atomic<float>*, numModules> moduleEnabled {};
    std::atomic<float>* bypass = nullptr;

    struct EqBand
    {
        std::atomic<float>* active = nullptr;
        std::atomic<float>* type = nullptr;
        std::atomic<float>* frequency = nullptr;
        std::atomic<float>* gain = nullptr;
        std::atomic<float>* q = nullptr;
        std::atomic<float>* slope = nullptr;
        std::atomic<float>* bypass = nullptr;
        std::atomic<float>* character = nullptr;
    };
    std::array<EqBand, eq::numBands> eqBands {};

    struct SidechainFilter
    {
        std::atomic<float>* on = nullptr;
        std::atomic<float>* frequency = nullptr;
        std::atomic<float>* slope = nullptr; // cuts
        std::atomic<float>* gain = nullptr;  // bell
        std::atomic<float>* q = nullptr;     // bell
    };

    struct Compressor
    {
        std::atomic<float>* style = nullptr;
        std::atomic<float>* threshold = nullptr;
        std::atomic<float>* ratio = nullptr;
        std::atomic<float>* knee = nullptr;
        std::atomic<float>* range = nullptr;
        std::atomic<float>* attack = nullptr;
        std::atomic<float>* release = nullptr;
        std::atomic<float>* autoRelease = nullptr;
        std::atomic<float>* lookahead = nullptr;
        std::atomic<float>* hold = nullptr;
        std::atomic<float>* makeup = nullptr;
        std::atomic<float>* autoGain = nullptr;
        std::atomic<float>* mix = nullptr;
        std::atomic<float>* sidechain = nullptr;
        std::atomic<float>* oversampling = nullptr;
        SidechainFilter highPass, lowPass, bell;
    };
    Compressor comp;

    struct SaturationBand
    {
        std::array<std::atomic<float>*, numSatFields> fields {};
    };

    struct Saturation
    {
        std::atomic<float>* bands = nullptr;
        std::atomic<float>* oversampling = nullptr;
        std::array<std::atomic<float>*, sat::maxCrossovers> crossovers {};
        std::array<std::atomic<float>*, sat::maxCrossovers> slopes {};
        std::array<SaturationBand, sat::maxBands> band {};
    };
    Saturation sat;

    struct Distortion
    {
        std::atomic<float>* mode = nullptr;
        std::atomic<float>* preHighPass = nullptr;
        std::atomic<float>* preLowPass = nullptr;
        std::atomic<float>* drive = nullptr;
        std::atomic<float>* tone = nullptr;
        std::atomic<float>* mix = nullptr;
        std::atomic<float>* output = nullptr;
        std::atomic<float>* bits = nullptr;
        std::atomic<float>* rate = nullptr;
        std::atomic<float>* oversampling = nullptr;
    };
    Distortion dist;
};

} // namespace pm::param
