// SPDX-License-Identifier: AGPL-3.0-or-later
// Copyright (C) 2026 JoseFrMunoz
// This file is part of P.Melodies. See LICENSE for the full license text.

#pragma once

#include <array>
#include <atomic>
#include <cstdint>

namespace pm::dsp
{

/**
    Hands a value from one writer thread to one reader thread without locks or allocation: the
    reader always gets the latest complete value the writer published, never a half-written one.

    Three copies: the writer fills its own, then swaps it with the shared "middle" one (marking it
    new); the reader, when the middle one is new, swaps it with its own. Neither thread ever
    touches the copy the other one is using.

    T must be trivially copyable in spirit (a plain struct): the reader copies it out.
*/
template <typename T>
class TripleBuffer
{
public:
    TripleBuffer() = default;
    explicit TripleBuffer (const T& initial) noexcept { buffers.fill (initial); }

    /** Writer thread: publishes a new value. */
    void write (const T& value) noexcept
    {
        buffers[back] = value;
        const auto previous = middle.exchange ((std::uint8_t) (back | freshBit), std::memory_order_acq_rel);
        back = (std::uint8_t) (previous & indexMask);
    }

    /** Reader thread: the latest published value (the same as last time if nothing new came). */
    const T& read() noexcept
    {
        if ((middle.load (std::memory_order_relaxed) & freshBit) != 0)
        {
            const auto previous = middle.exchange (front, std::memory_order_acq_rel);
            front = (std::uint8_t) (previous & indexMask);
        }
        return buffers[front];
    }

private:
    static constexpr std::uint8_t indexMask = 3;
    static constexpr std::uint8_t freshBit = 4;

    std::array<T, 3> buffers {};
    std::atomic<std::uint8_t> middle { 1 };
    std::uint8_t back = 0;  // writer's copy
    std::uint8_t front = 2; // reader's copy

    static_assert (std::atomic<std::uint8_t>::is_always_lock_free);
};

} // namespace pm::dsp
