// SPDX-License-Identifier: AGPL-3.0-or-later
// Copyright (C) 2026 JoseFrMunoz
// This file is part of P.Melodies. See LICENSE for the full license text.

#include "modules/dist/DistortionModule.h"

#include <cmath>

namespace pm::dist
{

namespace
{
using dsp::eq::BandSettings;
using dsp::eq::FilterType;

bool sameSettings (const BandSettings& a, const BandSettings& b) noexcept
{
    return a.type == b.type && juce::exactlyEqual (a.frequency, b.frequency) && juce::exactlyEqual (a.gainDb, b.gainDb)
           && juce::exactlyEqual (a.q, b.q) && a.slopeIndex == b.slopeIndex;
}

/** The same filter with its output mix set to the input alone: an identity with the same poles. */
dsp::eq::DigitalBand identityOf (dsp::eq::DigitalBand band) noexcept
{
    for (int i = 0; i < band.numSections; ++i)
    {
        auto& s = band.sections[(size_t) i];
        s.m0 = 1.0;
        s.m1 = 0.0;
        s.m2 = 0.0;
    }
    return band;
}

float dbToGain (float db) noexcept { return std::pow (10.0f, db / 20.0f); }
} // namespace

DistortionModule::DistortionModule() noexcept : ModuleBase (ModuleId::distortion, true) {}

void DistortionModule::setParameters (const ModuleParameters& parameters) noexcept
{
    pending = parameters.dist;
}

void DistortionModule::prepareCore (double baseRate, int /*blockSize*/, int channels)
{
    baseSampleRate = baseRate;
    numChannels = juce::jlimit (1, maxChannels, channels);
    setCoreSampleRate (baseRate);
}

void DistortionModule::setCoreSampleRate (double sampleRate) noexcept
{
    coreRate = sampleRate;
    glideSamples = juce::jmax (1, (int) std::lround (glideSeconds * sampleRate));
    modeStep = (float) (1.0 / juce::jmax (1.0, modeFadeSeconds * sampleRate));
    dcPole = (float) std::exp (-juce::MathConstants<double>::twoPi * dcBlockHz / sampleRate);
    quietSamplesNeeded = juce::jmax (1, (int) std::lround (standbyQuietSeconds * sampleRate));
    quietSamples = quietSamplesNeeded; // nothing has gone through yet: nothing loud to wait for

    drive.reset (sampleRate, glideSeconds);
    output.reset (sampleRate, glideSeconds);
    mix.reset (sampleRate, glideSeconds);
    bits.reset (sampleRate, glideSeconds);

    for (auto* f : { &highPass, &lowPass, &tone })
    {
        f->cascade.reset();
        f->active = false;
        f->wantedOn = false;
        f->offRemaining = 0;
    }

    applySettings (true);
}

void DistortionModule::resetCore() noexcept
{
    for (auto* f : { &highPass, &lowPass, &tone })
    {
        f->cascade.reset();
        f->active = false;
        f->wantedOn = false;
        f->offRemaining = 0;
    }
    for (auto& h : hold)
        h.reset();
    dcState.fill (0.0f);
    quietSamples = quietSamplesNeeded;
    applySettings (true);
}

void DistortionModule::updateFilter (GlideFilter& filter, bool on, const BandSettings& settings, bool jump) noexcept
{
    if (! on)
    {
        if (! filter.active)
            return;
        if (jump)
        {
            filter.active = filter.wantedOn = false;
            filter.cascade.reset();
            return;
        }
        if (filter.wantedOn)
        {
            // Glide out to the identity (same poles, output = input), then stop.
            filter.cascade.setCoefficients (identityOf (dsp::eq::designBand (filter.applied, coreRate)), glideSamples);
            filter.wantedOn = false;
            filter.offRemaining = glideSamples;
        }
        return;
    }

    if (filter.active && filter.wantedOn && ! jump && sameSettings (settings, filter.applied))
        return;

    const auto design = dsp::eq::designBand (settings, coreRate);
    if (jump)
    {
        filter.cascade.reset();
        filter.cascade.setCoefficients (design, 0);
    }
    else
    {
        if (! filter.active)
        {
            // Start from the identity so switching it on does not click.
            filter.cascade.reset();
            filter.cascade.setCoefficients (identityOf (design), 0);
        }
        filter.cascade.setCoefficients (design, glideSamples);
    }
    filter.applied = settings;
    filter.active = filter.wantedOn = true;
    filter.offRemaining = 0;
}

void DistortionModule::applySettings (bool jump) noexcept
{
    const auto setTarget = [jump] (auto& smoother, float value)
    {
        if (jump)
            smoother.setCurrentAndTargetValue (value);
        else
            smoother.setTargetValue (value);
    };

    setTarget (drive, dbToGain (juce::jlimit (0.0f, dsp::dist::maxDriveDb, pending.driveDb)));
    setTarget (output, dbToGain (juce::jlimit (-dsp::dist::maxOutputDb, dsp::dist::maxOutputDb, pending.outputDb)));
    setTarget (mix, juce::jlimit (0.0f, 1.0f, pending.mix));
    setTarget (bits, juce::jlimit (dsp::dist::minBits, dsp::dist::maxBits, pending.bits));

    const auto top = dsp::eq::frequencyLimit (coreRate);
    holdIncrement = (double) juce::jlimit (dsp::dist::minRateHz, dsp::dist::maxRateHz, pending.rateHz) / coreRate;
    // At or above the project rate it changes nothing (answer 7), whatever the oversampling.
    if (pending.rateHz >= baseSampleRate)
        holdIncrement = 1.0;

    BandSettings hp;
    hp.type = FilterType::lowCut;
    hp.frequency = juce::jlimit ((double) dsp::dist::minPreHighPassHz, juce::jmin ((double) dsp::dist::maxPreHighPassHz, top),
                                 (double) pending.preHighPassHz);
    hp.q = 1.0; // Butterworth
    hp.slopeIndex = 1; // 12 dB/oct
    updateFilter (highPass, pending.isHighPassOn(), hp, jump);

    BandSettings lp = hp;
    lp.type = FilterType::highCut;
    lp.frequency = juce::jlimit ((double) dsp::dist::minPreLowPassHz, juce::jmin ((double) dsp::dist::maxPreLowPassHz, top),
                                 (double) pending.preLowPassHz);
    updateFilter (lowPass, pending.isLowPassOn(), lp, jump);

    BandSettings tilt;
    tilt.type = FilterType::tiltShelf;
    tilt.frequency = dsp::dist::tonePivotHz;
    tilt.gainDb = juce::jlimit (-dsp::dist::maxToneDb, dsp::dist::maxToneDb, pending.toneDb);
    tilt.q = 0.7071;
    updateFilter (tone, ! juce::exactlyEqual (pending.toneDb, 0.0f), tilt, jump);

    const auto wantedMode = (dsp::dist::Mode) juce::jlimit (0, dsp::dist::numModes - 1, (int) pending.mode);
    if (jump)
    {
        mode = previousMode = wantedMode;
        modeFade = 1.0f;
    }
    else if (wantedMode != mode)
    {
        // Crossfade from what is heard now (a fade still running counts as the old mode).
        previousMode = modeFade >= 0.5f ? mode : previousMode;
        mode = wantedMode;
        modeFade = previousMode == mode ? 1.0f : 0.0f;
    }
}

void DistortionModule::processFilter (GlideFilter& filter, float* frame, int channels) noexcept
{
    if (! filter.active)
        return;
    filter.cascade.processFrame (frame, channels);
    if (filter.offRemaining > 0 && --filter.offRemaining == 0)
    {
        filter.active = false;
        filter.cascade.reset();
    }
}

float DistortionModule::shapeSample (dsp::dist::Mode m, float u, float step, int channel) noexcept
{
    const auto shaped = dsp::dist::shape (m, u, step);
    if (m == dsp::dist::Mode::downsample)
        return hold[(size_t) channel].process (shaped, holdIncrement);
    return shaped;
}

void DistortionModule::processCore (juce::dsp::AudioBlock<float> block, const SidechainBlock* /*sidechain*/) noexcept
{
    applySettings (false);

    const auto numSamples = (int) block.getNumSamples();
    const auto channels = juce::jmin ((int) block.getNumChannels(), numChannels);
    std::array<float*, maxChannels> data {};
    for (int ch = 0; ch < channels; ++ch)
        data[(size_t) ch] = block.getChannelPointer ((size_t) ch);

    std::array<float, maxChannels> frame {};
    for (int i = 0; i < numSamples; ++i)
    {
        const auto g = drive.getNextValue();
        const auto wet = mix.getNextValue();
        const auto out = output.getNextValue();
        const auto bitDepth = bits.getNextValue();
        const auto fading = modeFade < 1.0f;
        const auto crushing = mode == dsp::dist::Mode::bitcrusher || (fading && previousMode == dsp::dist::Mode::bitcrusher);
        const auto step = crushing ? dsp::dist::bitStep (bitDepth) : 1.0f;
        if (fading)
            modeFade = juce::jmin (1.0f, modeFade + modeStep);

        for (int ch = 0; ch < channels; ++ch)
            frame[(size_t) ch] = data[(size_t) ch][i];

        processFilter (highPass, frame.data(), channels);
        processFilter (lowPass, frame.data(), channels);

        auto loud = false;
        for (int ch = 0; ch < channels; ++ch)
        {
            const auto p = frame[(size_t) ch];
            const auto u = p * g;
            loud = loud || ! (std::abs (u) <= 1.0f);
            auto shaped = shapeSample (mode, u, step, ch);
            if (fading)
            {
                const auto old = shapeSample (previousMode, u, step, ch);
                shaped = old + modeFade * (shaped - old);
            }

            // DC blocker on the residual only: an identity curve leaves p untouched.
            const auto residual = shaped - p;
            auto& z = dcState[(size_t) ch];
            const auto blocked = residual - z;
            z = residual - dcPole * blocked;
            frame[(size_t) ch] = p + blocked;
        }

        quietSamples = loud ? 0 : juce::jmin (quietSamples + 1, quietSamplesNeeded);

        processFilter (tone, frame.data(), channels);

        for (int ch = 0; ch < channels; ++ch)
        {
            const auto dry = data[(size_t) ch][i];
            data[(size_t) ch][i] = (dry + wet * (frame[(size_t) ch] - dry)) * out;
        }
    }
}

bool DistortionModule::isCoreIdle() const noexcept
{
    const auto identityInside = [] (dsp::dist::Mode m)
    { return m == dsp::dist::Mode::hardClip || m == dsp::dist::Mode::foldback; };

    if (! identityInside (mode) || modeFade < 1.0f || ! identityInside ((dsp::dist::Mode) pending.mode))
        return false;
    if (highPass.active || lowPass.active || tone.active || pending.isHighPassOn() || pending.isLowPassOn()
        || ! juce::exactlyEqual (pending.toneDb, 0.0f))
        return false;
    if (drive.isSmoothing() || ! juce::exactlyEqual (drive.getCurrentValue(), 1.0f) || pending.driveDb > 0.0f)
        return false;
    if (output.isSmoothing() || ! juce::exactlyEqual (output.getCurrentValue(), 1.0f) || ! juce::exactlyEqual (pending.outputDb, 0.0f))
        return false;
    if (quietSamples < quietSamplesNeeded)
        return false;
    for (const auto z : dcState)
        if (! (std::abs (z) < standbyResidual))
            return false;
    return true;
}

void DistortionModule::copyCoreStateFrom (const ModuleBase& other) noexcept
{
    const auto* o = dynamic_cast<const DistortionModule*> (&other);
    if (o == nullptr)
        return;

    pending = o->pending;
    highPass = o->highPass;
    lowPass = o->lowPass;
    tone = o->tone;
    drive = o->drive;
    output = o->output;
    mix = o->mix;
    bits = o->bits;
    hold = o->hold;
    holdIncrement = o->holdIncrement;
    dcState = o->dcState;
    quietSamples = o->quietSamples;
    mode = o->mode;
    previousMode = o->previousMode;
    modeFade = o->modeFade;
}

void DistortionModule::observe (juce::dsp::AudioBlock<const float> alignedInput, juce::dsp::AudioBlock<const float> out,
                                const SidechainBlock* /*sidechain*/, bool /*wetHeard*/) noexcept
{
    if (scope == nullptr)
        return;

    const auto numSamples = (int) out.getNumSamples();
    const auto channels = (int) juce::jmin (out.getNumChannels(), alignedInput.getNumChannels());
    if (channels <= 0)
        return;
    const auto scale = 1.0f / (float) channels;

    std::array<dsp::dist::ScopeFrame, 256> frames {};
    for (int start = 0; start < numSamples; start += (int) frames.size())
    {
        const auto count = juce::jmin ((int) frames.size(), numSamples - start);
        for (int i = 0; i < count; ++i)
        {
            auto in = 0.0f, o = 0.0f;
            for (int ch = 0; ch < channels; ++ch)
            {
                in += alignedInput.getSample (ch, start + i);
                o += out.getSample (ch, start + i);
            }
            frames[(size_t) i] = { in * scale, o * scale };
        }
        scope->getFrames().push (frames.data(), count);
    }
}

} // namespace pm::dist
