// Copyright (c) 2026 Softik Inquisitor (https://t.me/softik_inquisitor). SPDX-License-Identifier: CC-BY-NC-SA-4.0 (see LICENSE).
#pragma once

#include <numbers>

namespace mc::math {

// Correctly rounded float32 pi-family constants (replaces scattered hand-typed literals).
inline constexpr float kPi        = std::numbers::pi_v<float>;
inline constexpr float kHalfPi    = kPi * 0.5f;
inline constexpr float kTwoPi     = kPi * 2.0f;
inline constexpr float kInvTwoPi  = 1.0f / kTwoPi;
inline constexpr float kTwoOverPi = 2.0f / kPi;

// Narrowed from double so kRadToDeg lands on 0x42652EE1 instead of float-division 0x42652EE0.
inline constexpr float kRadToDeg  = static_cast<float>(180.0 / std::numbers::pi);
inline constexpr float kDegToRad  = static_cast<float>(std::numbers::pi / 180.0);

// Note: kPiOver2Hi/Lo/Lo2 in sim/math_sse2_*.cpp and renderer_opt.cpp are Dekker splits, kept separate.

} // namespace mc::math
