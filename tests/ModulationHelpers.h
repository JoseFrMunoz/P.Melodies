// SPDX-License-Identifier: AGPL-3.0-or-later
// Copyright (C) 2026 JoseFrMunoz
// This file is part of P.Melodies. See LICENSE for the full license text.

#pragma once

#include "modules/sat/SatModulation.h"

namespace pmtest
{

/**
    The heaviest modulation the saturation allows: 4 followers and 4 generators, and all 32 slots
    used (every crossover; drive, low, feedback frequency and presence of every band; and a few
    more, one of them modulating another slot). For the real-time and CPU tests.
*/
inline pm::sat::mod::Settings fullModulation (int numBands, bool sidechain = false)
{
    using namespace pm::sat::mod;
    Settings m;
    for (int f = 0; f < maxFollowers; ++f)
    {
        const auto s = m.addSource (false);
        m.followers[(size_t) f].input = f == 0 && sidechain ? inputSidechain : (f % 2 == 0 ? inputMain : bandInput (f % numBands));
        m.followers[(size_t) f].transient = f % 2 == 1;
        (void) s;
    }
    for (int g = 0; g < maxGenerators; ++g)
    {
        (void) m.addSource (true);
        m.generators[(size_t) g].input = g % 2 == 0 ? inputMain : bandInput ((g + 1) % numBands);
        m.generators[(size_t) g].thresholdDb = -30.0f - 4.0f * (float) g;
        m.generators[(size_t) g].attackMs = 2.0f;
        m.generators[(size_t) g].decayMs = 40.0f;
        m.generators[(size_t) g].holdMs = 5.0f;
        m.generators[(size_t) g].releaseMs = 60.0f;
    }

    int source = 0;
    const auto next = [&source] { return source++ % maxSources; };
    for (int j = 0; j < numBands - 1; ++j)
        m.connect (next(), Target::forCrossover (j));
    for (const auto field : { BandTarget::drive, BandTarget::low, BandTarget::feedbackFrequency, BandTarget::presence })
        for (int b = 0; b < numBands; ++b)
            m.connect (next(), Target::forBand (b, field));
    const auto used = [&m]
    {
        int n = 0;
        for (const auto& slot : m.slots)
            n += slot.exists ? 1 : 0;
        return n;
    };
    // Fill up to the last slot with the other knobs, then that one modulates the first slot.
    for (const auto field : { BandTarget::level, BandTarget::mix, BandTarget::dynamics, BandTarget::high, BandTarget::mid })
        for (int b = 0; b < numBands && used() < maxSlots - 1; ++b)
            m.connect (next(), Target::forBand (b, field));
    m.connect (m.slots[0].source == generatorSource (3) ? generatorSource (2) : generatorSource (3), Target::forSlot (0));
    for (auto& slot : m.slots)
        slot.amount = 0.35f;
    m.sanitise();
    return m;
}

} // namespace pmtest
