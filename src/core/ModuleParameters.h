// SPDX-License-Identifier: AGPL-3.0-or-later
// Copyright (C) 2026 JoseFrMunoz
// This file is part of P.Melodies. See LICENSE for the full license text.

#pragma once

#include "modules/comp/CompParameters.h"
#include "modules/eq/EqParameters.h"
#include "modules/sat/SatParameters.h"

namespace pm
{

/**
    Per-module settings, taken once per audio block together with the global ones. Each module
    reads its own part in ModuleBase::setParameters(). The distortion adds its part in phase 4.
*/
struct ModuleParameters
{
    eq::Parameters eq;
    comp::Parameters comp;
    sat::Parameters sat;
};

} // namespace pm
