// SPDX-License-Identifier: AGPL-3.0-or-later
// Copyright (C) 2026 JoseFrMunoz
// This file is part of P.Melodies. See LICENSE for the full license text.

#include "modules/sat/ToneTables.h"

#include "modules/sat/SaturationBand.h"

#include <algorithm>
#include <cmath>
#include <map>
#include <mutex>

namespace pm::sat
{

ToneTables::ToneTables (double rate) : baseRate (rate)
{
    for (int f = 0; f < numFactors; ++f)
    {
        const auto sampleRate = baseRate * dsp::OversamplingEngine::factorForIndex (f);
        for (int t = 0; t < numToneBands; ++t)
        {
            dsp::eq::BandSettings settings;
            settings.type = SaturationBand::toneType (t);
            settings.frequency = SaturationBand::toneHz[(size_t) t];
            settings.q = SaturationBand::toneQ[(size_t) t];

            for (int i = 0; i < numPoints; ++i)
            {
                settings.gainDb = -maxToneDb + stepDb * (float) i;
                const auto band = dsp::eq::designBand (settings, sampleRate);
                jassert (band.numSections == 1);
                const auto& s = band.sections[0];
                entries[(size_t) f][(size_t) t][(size_t) i] = { (float) s.g, (float) s.k, (float) s.m0, (float) s.m1, (float) s.m2 };
                firstOrder[(size_t) t] = s.firstOrder;
            }
        }
    }
}

std::shared_ptr<const ToneTables> ToneTables::forBaseRate (double baseRate)
{
    static std::mutex mutex;
    static std::map<double, std::weak_ptr<const ToneTables>> cache;

    const std::scoped_lock lock (mutex);
    auto& entry = cache[baseRate];
    if (auto tables = entry.lock())
        return tables;

    auto tables = std::make_shared<const ToneTables> (baseRate);
    entry = tables;
    return tables;
}

dsp::eq::DigitalBand ToneTables::lookup (int factorIndex, int tone, float gainDb) const noexcept
{
    const auto f = (size_t) std::clamp (factorIndex, 0, numFactors - 1);
    const auto t = (size_t) std::clamp (tone, 0, numToneBands - 1);
    const auto position = (std::clamp (gainDb, -maxToneDb, maxToneDb) + maxToneDb) / stepDb;
    const auto i = std::min ((int) position, numPoints - 2);
    const auto frac = position - (float) i;

    const auto& a = entries[f][t][(size_t) i];
    const auto& b = entries[f][t][(size_t) i + 1];
    const auto mix = [frac] (float x, float y) { return (double) (x + frac * (y - x)); };

    dsp::eq::DigitalBand band;
    band.numSections = 1;
    auto& s = band.sections[0];
    s.g = mix (a.g, b.g);
    s.k = mix (a.k, b.k);
    s.m0 = mix (a.m0, b.m0);
    s.m1 = mix (a.m1, b.m1);
    s.m2 = mix (a.m2, b.m2);
    s.firstOrder = firstOrder[t];
    return band;
}

} // namespace pm::sat
