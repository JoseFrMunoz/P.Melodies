// SPDX-License-Identifier: AGPL-3.0-or-later
// Copyright (C) 2026 JoseFrMunoz
// This file is part of P.Melodies. See LICENSE for the full license text.

#pragma once

#include "dsp/LockFreeFifo.h"

#include <atomic>

namespace pm::dsp::dist
{

/** One base-rate sample of the waveform display: the module input and output, mono. */
struct ScopeFrame
{
    float input = 0.0f;
    float output = 0.0f;
};

/**
    What the distortion tells its waveform display: input and output samples, aligned in time,
    through the lock-free FIFO of phase 0. One producer (the distortion of the module set that is
    heard) and one consumer (the interface), which finds the trigger point itself.
*/
class DistortionScope
{
public:
    /** Allocates the FIFO: a quarter of a second at the given rate. Not real-time safe. */
    void prepare (double sampleRate)
    {
        rate.store (sampleRate);
        fifo.prepare (juce::jmax (1024, juce::nextPowerOfTwo ((int) (0.25 * sampleRate))));
    }

    LockFreeFifo<ScopeFrame>& getFrames() noexcept { return fifo; }

    /** Base sample rate of the frames (set in prepare(); read by the interface). */
    double getSampleRate() const noexcept { return rate.load(); }

private:
    LockFreeFifo<ScopeFrame> fifo;
    std::atomic<double> rate { 44100.0 };
};

} // namespace pm::dsp::dist
