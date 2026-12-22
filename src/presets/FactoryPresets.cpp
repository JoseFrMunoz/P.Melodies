// SPDX-License-Identifier: AGPL-3.0-or-later
// Copyright (C) 2026 JoseFrMunoz
// This file is part of P.Melodies. See LICENSE for the full license text.

#include "presets/FactoryPresets.h"

#include "core/ChainOrder.h"
#include "core/Parameters.h"
#include "core/SoundState.h"
#include "presets/PresetLibrary.h"

namespace pm::presets
{

namespace
{
using param::EqField;
using param::SatField;

// Choice indices, as in the parameter lists (core/Parameters.cpp).
enum EqType { bell = 0, lowShelf = 1, highShelf = 2, lowCut = 3, highCut = 4 };
enum EqSlope { db12 = 1, db24 = 3 };
enum CompStyle { clean = 0, classic = 1, opto = 2, vocal = 3, bus = 5, punch = 6 };
enum SatStyle
{
    tapeClean = 0, tapeWarm = 1, tapeDriven = 2, tubeWarm = 4, tubeDriven = 5,
    transformerHeavy = 7, clipSoft = 11, ampCrunch = 14
};
enum DistType { hardClip = 0, fuzz = 3, bitcrusher = 4, downsample = 5 };

/** Writes a sound from a few values; everything else keeps its default when it loads. */
class Builder
{
public:
    explicit Builder (const char* chainOrder = "eq,compressor,saturation,distortion") : sound (sound::soundType)
    {
        sound.setProperty (sound::chainOrderProperty, chain::toText (chain::fromText (chainOrder)), nullptr);
    }

    Builder& set (const juce::String& id, float value)
    {
        juce::ValueTree entry (sound::paramType);
        entry.setProperty (sound::idProperty, id, nullptr);
        entry.setProperty (sound::valueProperty, value, nullptr);
        sound.appendChild (entry, nullptr);
        return *this;
    }

    Builder& off (const char* moduleEnabledId) { return set (moduleEnabledId, 0.0f); }

    /** EQ band n (1–8): type, frequency, gain, Q and slope (cuts). */
    Builder& eq (int band, EqType type, float hz, float gainDb = 0.0f, float q = 1.0f, EqSlope slope = db12)
    {
        const auto b = band - 1;
        return set (param::eqBandId (b, EqField::active), 1.0f)
            .set (param::eqBandId (b, EqField::type), (float) type)
            .set (param::eqBandId (b, EqField::frequency), hz)
            .set (param::eqBandId (b, EqField::gain), gainDb)
            .set (param::eqBandId (b, EqField::q), q)
            .set (param::eqBandId (b, EqField::slope), (float) slope);
    }

    Builder& comp (CompStyle style, float thresholdDb, float ratio, float attackMs, float releaseMs, bool autoGain = true)
    {
        return set (param::id::compStyle, (float) style)
            .set (param::id::compThreshold, thresholdDb)
            .set (param::id::compRatio, ratio)
            .set (param::id::compAttack, attackMs)
            .set (param::id::compRelease, releaseMs)
            .set (param::id::compAutoGain, autoGain ? 1.0f : 0.0f);
    }

    /** Saturation band n (1–6): style, drive and mix. */
    Builder& sat (int band, SatStyle style, float driveDb, float mixPercent = 100.0f)
    {
        const auto b = band - 1;
        return set (param::satBandId (b, SatField::style), (float) style)
            .set (param::satBandId (b, SatField::drive), driveDb)
            .set (param::satBandId (b, SatField::mix), mixPercent);
    }

    Builder& satField (int band, SatField field, float value) { return set (param::satBandId (band - 1, field), value); }

    Builder& dist (DistType type, float driveDb, float mixPercent, float outputDb = 0.0f)
    {
        return set (param::id::distType, (float) type)
            .set (param::id::distDrive, driveDb)
            .set (param::id::distMix, mixPercent)
            .set (param::id::distOutput, outputDb);
    }

    juce::ValueTree sound;
};

std::vector<FactoryPreset> makeAll()
{
    const auto voice = category::voice, bass = category::bass808, melody = category::melody(), drums = category::drumBus();
    const auto utf8 = [] (const char* text) { return juce::String (juce::CharPointer_UTF8 (text)); };
    std::vector<FactoryPreset> list;
    const auto add = [&] (juce::String name, juce::String categoryName, Builder& b)
    { list.push_back ({ std::move (name), std::move (categoryName), b.sound }); };

    // Init: everything at its neutral default.
    {
        Builder b;
        add ("Por defecto", category::init, b);
    }

    // Voz -----------------------------------------------------------------------------------
    {
        Builder b; // clean and present: low cut, less boxiness, some air; gentle vocal levelling
        b.eq (1, lowCut, 90.0f, 0.0f, 0.7f, db24).eq (2, bell, 320.0f, -2.5f, 1.2f).eq (3, highShelf, 10000.0f, 3.0f, 0.7f)
            .comp (vocal, -20.0f, 3.0f, 5.0f, 80.0f).sat (1, tapeClean, 3.0f, 60.0f).off (param::id::distortionEnabled);
        add ("Voz clara", voice, b);
    }
    {
        Builder b; // warm and smooth: opto levelling and tube colour
        b.eq (1, lowCut, 80.0f, 0.0f, 0.7f, db24).eq (2, bell, 200.0f, 1.5f, 0.9f).eq (3, bell, 3200.0f, -1.5f, 2.0f)
            .eq (4, highShelf, 12000.0f, 1.5f, 0.7f).comp (opto, -18.0f, 3.0f, 10.0f, 220.0f).sat (1, tubeWarm, 6.0f, 50.0f)
            .off (param::id::distortionEnabled);
        add (utf8 ("Voz c\xc3\xa1lida"), voice, b);
    }
    {
        Builder b; // upfront: firmer compression, presence lift, a touch of driven tape
        b.eq (1, lowCut, 100.0f, 0.0f, 0.7f, db24).eq (2, bell, 5000.0f, 3.0f, 1.0f)
            .comp (vocal, -24.0f, 4.0f, 2.0f, 60.0f).sat (1, tapeDriven, 4.0f, 40.0f).satField (1, SatField::presence, 2.0f)
            .off (param::id::distortionEnabled);
        add ("Voz al frente", voice, b);
    }
    {
        Builder b; // telephone-like band, compressed, a bit crushed
        b.eq (1, lowCut, 300.0f, 0.0f, 0.7f, db24).eq (2, highCut, 4000.0f, 0.0f, 0.7f, db24).eq (3, bell, 1500.0f, 3.0f, 1.0f)
            .comp (classic, -22.0f, 6.0f, 3.0f, 90.0f).off (param::id::saturationEnabled)
            .dist (bitcrusher, 6.0f, 40.0f, -2.0f).set (param::id::distBits, 10.0f).set (param::id::distRate, 16000.0f);
        add ("Voz lo-fi", voice, b);
    }

    // 808 -----------------------------------------------------------------------------------
    {
        Builder b; // body: subsonic cut, low boost, harmonics on the upper band so it reads on small speakers
        b.eq (1, lowCut, 25.0f, 0.0f, 0.7f, db24).eq (2, bell, 60.0f, 2.0f, 1.5f).comp (punch, -15.0f, 3.0f, 20.0f, 150.0f)
            .set (param::id::satBands, 2.0f).set (param::satCrossoverId (1), 120.0f)
            .sat (1, tapeWarm, 4.0f).sat (2, transformerHeavy, 8.0f).off (param::id::distortionEnabled);
        add ("808 con cuerpo", bass, b);
    }
    {
        Builder b; // clean and controlled: mud cut and steady level
        b.eq (1, lowCut, 25.0f, 0.0f, 0.7f, db24).eq (2, bell, 250.0f, -3.0f, 1.0f).comp (clean, -18.0f, 4.0f, 15.0f, 120.0f)
            .off (param::id::saturationEnabled).off (param::id::distortionEnabled);
        add ("808 limpio", bass, b);
    }
    {
        Builder b ("eq,saturation,distortion,compressor"); // fuzz in parallel, compressor last to hold the level
        b.eq (1, lowCut, 30.0f, 0.0f, 0.7f, db24).sat (1, tubeDriven, 10.0f, 70.0f)
            .dist (fuzz, 12.0f, 35.0f, -4.0f).set (param::id::distTone, 2.0f).comp (clean, -12.0f, 2.0f, 10.0f, 120.0f);
        add ("808 distorsionado", bass, b);
    }
    {
        Builder b; // aggressive: clipped lows, crunchy highs and a hard clip on top
        b.eq (1, lowCut, 28.0f, 0.0f, 0.7f, db24).comp (punch, -14.0f, 4.0f, 15.0f, 120.0f)
            .set (param::id::satBands, 2.0f).set (param::satCrossoverId (1), 100.0f)
            .sat (1, clipSoft, 6.0f).sat (2, ampCrunch, 12.0f).dist (hardClip, 6.0f, 100.0f, -3.0f);
        add ("808 agresivo", bass, b);
    }

    // Melodía -------------------------------------------------------------------------------
    {
        Builder b; // bright pluck: tight lows, lifted top, snappy compression
        b.eq (1, lowCut, 150.0f, 0.0f, 0.7f, db24).eq (2, bell, 2500.0f, 2.0f, 1.0f).eq (3, highShelf, 8000.0f, 4.0f, 0.7f)
            .comp (punch, -20.0f, 4.0f, 10.0f, 80.0f).sat (1, tapeClean, 3.0f).off (param::id::distortionEnabled);
        add ("Pluck brillante", melody, b);
    }
    {
        Builder b; // warm pad: darker top, slow gentle compression, tape
        b.eq (1, lowCut, 120.0f, 0.0f, 0.7f, db12).eq (2, bell, 400.0f, 1.0f, 0.8f).eq (3, highShelf, 9000.0f, -3.0f, 0.7f)
            .comp (opto, -16.0f, 2.0f, 30.0f, 300.0f).sat (1, tapeWarm, 5.0f, 70.0f).off (param::id::distortionEnabled);
        add (utf8 ("Pad c\xc3\xa1lido"), melody, b);
    }
    {
        Builder b; // lead with body: mids forward, two tube bands
        b.eq (1, lowCut, 120.0f, 0.0f, 0.7f, db24).eq (2, bell, 800.0f, 2.0f, 1.0f).comp (classic, -18.0f, 4.0f, 8.0f, 100.0f)
            .set (param::id::satBands, 2.0f).set (param::satCrossoverId (1), 800.0f)
            .sat (1, tubeWarm, 6.0f).sat (2, tubeDriven, 8.0f, 60.0f).off (param::id::distortionEnabled);
        add ("Lead con cuerpo", melody, b);
    }
    {
        Builder b; // lo-fi piano: narrow band, driven tape, a little downsampling
        b.eq (1, lowCut, 200.0f, 0.0f, 0.7f, db24).eq (2, highCut, 6000.0f, 0.0f, 0.7f, db12)
            .comp (opto, -18.0f, 3.0f, 20.0f, 250.0f).sat (1, tapeDriven, 8.0f)
            .dist (downsample, 0.0f, 30.0f).set (param::id::distRate, 22050.0f);
        add ("Piano lo-fi", melody, b);
    }

    // Bus de batería ------------------------------------------------------------------------
    {
        Builder b; // glue: slow attack, auto release, soft knee, light tape
        b.eq (1, lowCut, 25.0f, 0.0f, 0.7f, db24).comp (bus, -18.0f, 2.0f, 10.0f, 200.0f)
            .set (param::id::compAutoRelease, 1.0f).set (param::id::compKnee, 6.0f).sat (1, tapeWarm, 3.0f, 50.0f)
            .off (param::id::distortionEnabled);
        add ("Pegamento de bus", drums, b);
    }
    {
        Builder b; // parallel punch: heavy compression mixed under the dry signal
        b.comp (punch, -30.0f, 8.0f, 1.0f, 80.0f).set (param::id::compMix, 40.0f).sat (1, transformerHeavy, 6.0f)
            .off (param::id::distortionEnabled);
        add ("Golpe paralelo", drums, b);
    }
    {
        Builder b; // air: less boxiness, lifted top, driven tape on the highs only
        b.eq (1, bell, 400.0f, -2.0f, 1.0f).eq (2, highShelf, 10000.0f, 3.0f, 0.7f).comp (bus, -16.0f, 2.0f, 15.0f, 150.0f)
            .set (param::id::satBands, 3.0f).set (param::satCrossoverId (1), 150.0f).set (param::satCrossoverId (2), 5000.0f)
            .sat (1, tubeWarm, 3.0f).sat (2, tapeClean, 0.0f).sat (3, tapeDriven, 6.0f).off (param::id::distortionEnabled);
        add (utf8 ("Bater\xc3\xad" "a con aire"), drums, b);
    }
    {
        Builder b; // crushed: squashed, crunchy and bit-reduced in parallel
        b.comp (classic, -25.0f, 10.0f, 2.0f, 60.0f).sat (1, ampCrunch, 10.0f, 50.0f)
            .dist (bitcrusher, 0.0f, 35.0f, -3.0f).set (param::id::distBits, 8.0f);
        add (utf8 ("Bater\xc3\xad" "a triturada"), drums, b);
    }

    return list;
}
} // namespace

const std::vector<FactoryPreset>& factoryPresets()
{
    static const std::vector<FactoryPreset> list = makeAll();
    return list;
}

} // namespace pm::presets
