// SPDX-License-Identifier: AGPL-3.0-or-later
// Copyright (C) 2026 JoseFrMunoz
// This file is part of P.Melodies. See LICENSE for the full license text.

#pragma once

#include "modules/sat/SatModulation.h"

#include <array>
#include <atomic>
#include <cstdint>

namespace pm::sat::mod
{

/**
    What the modulation is doing right now, for the interface: written by the saturation that is
    heard (once per audio block), read by the editor at 30 Hz. Atomics only: no locks, no
    allocation.

    - Each source: its output, the level it hears, and for a generator its stage and progress.
    - History: the last 2 s of each source (level heard and output), 128 points per second, for
      the follower's graph and the live thumbnails.
    - Each destination: where the modulation takes it now, in the knob's 0–1 scale (−1 when
      nothing modulates it).
*/
class Monitor
{
public:
    static constexpr int historyLength = 256;
    static constexpr double historyRateHz = 128.0;

    struct Source
    {
        std::atomic<float> output { 0.0f };
        std::atomic<float> inputDb { -100.0f };
        std::atomic<int> stage { 0 };          // generators: EnvelopeGenerator::Stage
        std::atomic<float> progress { 0.0f };  // generators: through the current stage
        std::atomic<bool> gateOpen { false };  // generators
        std::atomic<bool> running { false };   // the source exists and the saturation runs it
    };

    Monitor() noexcept
    {
        for (auto& d : destinations)
            d.store (-1.0f, std::memory_order_relaxed);
    }

    std::array<Source, maxSources> sources;
    std::array<std::atomic<float>, numDestinations> destinations;

    /** Writer: one history point for every source (level heard 0–1, output). */
    void pushHistory (const std::array<float, maxSources>& inputs, const std::array<float, maxSources>& outputs) noexcept
    {
        const auto n = written.load (std::memory_order_relaxed);
        const auto index = (size_t) (n % (std::uint32_t) historyLength);
        for (size_t s = 0; s < (size_t) maxSources; ++s)
        {
            historyInput[s][index].store (inputs[s], std::memory_order_relaxed);
            historyOutput[s][index].store (outputs[s], std::memory_order_relaxed);
        }
        written.store (n + 1, std::memory_order_release);
    }

    /** Reader: number of points written so far (the latest is at count − 1). */
    std::uint32_t getHistoryCount() const noexcept { return written.load (std::memory_order_acquire); }

    /** Reader: point `n` (count − historyLength ≤ n < count) of a source. */
    float historyInputAt (int source, std::uint32_t n) const noexcept
    {
        return historyInput[(size_t) source][(size_t) (n % (std::uint32_t) historyLength)].load (std::memory_order_relaxed);
    }

    float historyOutputAt (int source, std::uint32_t n) const noexcept
    {
        return historyOutput[(size_t) source][(size_t) (n % (std::uint32_t) historyLength)].load (std::memory_order_relaxed);
    }

private:
    std::array<std::array<std::atomic<float>, historyLength>, maxSources> historyInput {};
    std::array<std::array<std::atomic<float>, historyLength>, maxSources> historyOutput {};
    std::atomic<std::uint32_t> written { 0 };
};

} // namespace pm::sat::mod
