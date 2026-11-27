// SPDX-License-Identifier: AGPL-3.0-or-later
// Copyright (C) 2026 JoseFrMunoz
// This file is part of P.Melodies. See LICENSE for the full license text.

#pragma once

#include <algorithm>
#include <cmath>

/**
    Static saturation curves (docs/dsp/saturacion.md, §2). Reusable pieces: the saturation styles
    use them, and so could the pending EQ extension of §13 (saturating the boosted frequency).

    Every curve f has f(0) = 0 and f'(0) = 1, so small signals pass unchanged, and stays bounded,
    so it can sit inside a feedback loop. curveAmount() scales one by a drive amount `a`:
        f_a(u) = f(a·u) / a
    which is the identity for a → 0 and saturates harder as `a` grows, at a ceiling of 1/a.
*/
namespace pm::dsp::sat
{

/**
    tanh to within 1.1e-7, monotonic, about three times faster than std::tanh: a Padé
    approximant (Lambert's continued fraction) near 0, where it is exact to float precision, and
    1 − 2 / (e^2|x| + 1) further out.
*/
inline float fastTanh (float x) noexcept
{
    const auto a = std::abs (x);
    if (a < 0.5f)
    {
        const auto x2 = x * x;
        return x * (135135.0f + x2 * (17325.0f + x2 * (378.0f + x2)))
               / (135135.0f + x2 * (62370.0f + x2 * (3150.0f + 28.0f * x2)));
    }
    return std::copysign (1.0f - 2.0f / (std::exp (2.0f * std::min (a, 20.0f)) + 1.0f), x);
}

enum class CurveShape
{
    tanh,       // the classic soft saturation
    arctan,     // softer: approaches its ceiling slowly
    algebraic,  // u / √(1 + u²): even softer, used for transformers
    cubic,      // cubic soft clipper: reaches its ceiling exactly at u = 1.5
    softKnee,   // linear up to a knee, then a parabola to the ceiling
    hardClip,   // flat ceiling: the hardest, rich in high harmonics
    asymmetric  // tanh with a bias: both halves saturate differently (even harmonics)
};

/** Curve plus its shape parameter: the knee for softKnee, the bias for asymmetric. */
struct Curve
{
    CurveShape shape = CurveShape::tanh;
    float parameter = 0.0f;
    float biasTanh = 0.0f; // asymmetric: tanh (bias)

    static Curve make (CurveShape shape, float parameter = 0.0f) noexcept
    {
        Curve c;
        c.shape = shape;
        c.parameter = parameter;
        c.biasTanh = std::tanh (parameter);
        return c;
    }

    /** The unscaled curve, f(u). */
    float operator() (float u) const noexcept
    {
        switch (shape)
        {
            case CurveShape::tanh:
                return fastTanh (u);

            case CurveShape::arctan:
                return 0.63661977f * std::atan (1.57079633f * u); // (2/π) atan (π/2 · u)

            case CurveShape::algebraic:
                return u / std::sqrt (1.0f + u * u);

            case CurveShape::cubic:
            {
                const auto x = std::clamp (u, -1.5f, 1.5f);
                return x - (4.0f / 27.0f) * x * x * x;
            }

            case CurveShape::softKnee:
            {
                const auto knee = std::clamp (parameter, 0.0f, 0.99f);
                const auto magnitude = std::abs (u);
                if (magnitude <= knee)
                    return u;
                const auto end = 2.0f - knee;
                const auto y = magnitude >= end ? 1.0f : magnitude - (magnitude - knee) * (magnitude - knee) / (4.0f * (1.0f - knee));
                return u < 0.0f ? -y : y;
            }

            case CurveShape::hardClip:
                return std::clamp (u, -1.0f, 1.0f);

            case CurveShape::asymmetric:
            {
                // (tanh (u + b) − tanh b) / tanh'(b), written as tanh u / (1 + tanh b · tanh u) (the
                // addition formula): exactly 0 at 0, slope 1, ceilings 1/(1 + tanh b) and
                // −1/(1 − tanh b).
                const auto t = fastTanh (u);
                return t / (1.0f + biasTanh * t);
            }
        }
        return u;
    }

    /** f_a(u) = f(a·u) / a: the identity for a → 0, harder as a grows. */
    float withAmount (float u, float amount) const noexcept
    {
        if (amount < 1.0e-6f)
            return u;
        return (*this) (amount * u) / amount;
    }

    /** True when the two halves differ (the output then carries DC to remove). */
    bool isAsymmetric() const noexcept { return shape == CurveShape::asymmetric && (parameter > 0.0f || parameter < 0.0f); }
};

} // namespace pm::dsp::sat
