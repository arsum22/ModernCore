// Copyright (c) 2026 Softik Inquisitor (https://t.me/softik_inquisitor). SPDX-License-Identifier: CC-BY-NC-SA-4.0 (see LICENSE).
#pragma once

#include <numbers>

namespace mc::math {

// One definition per constant instead of twenty hand-typed literals (issue #183). Everything here is
// the correctly rounded float nearest to the real value: kPi = 0x40490FDB, kHalfPi = 0x3FC90FDB,
// kTwoPi = 0x40C90FDB. A literal with one digit too few (1.5707963f) rounds to 0x3FC90FDA, one ULP
// low - which is exactly the drift this header exists to stop.
inline constexpr float kPi       = std::numbers::pi_v<float>;
inline constexpr float kHalfPi   = kPi / 2.0f;
inline constexpr float kTwoPi    = kPi * 2.0f;
inline constexpr float kInvTwoPi = 1.0f / kTwoPi;
inline constexpr float kTwoOverPi = 2.0f / kPi;

// Degree conversions are computed in double and then narrowed: 180.0f / kPi evaluated in float lands
// on 0x42652EE0, one ULP below the correctly rounded 57.29577951f (0x42652EE1). tests/math_consts.cpp
// pins both, so nobody "simplifies" this back into a float division.
inline constexpr float kRadToDeg = static_cast<float>(180.0 / std::numbers::pi);
inline constexpr float kDegToRad = static_cast<float>(std::numbers::pi / 180.0);

// Double precision twin for the few call sites that reduce angles in double (no float round trip).
inline constexpr double kPiD = std::numbers::pi;

// Deliberately NOT here: the kPiOver2Hi / kPiOver2Lo / kPiOver2Lo2 pairs in src/sim/math_sse2_*.cpp
// and renderer_opt.cpp are a double-float (Dekker) split of pi/2 used for exact range reduction, not
// a decimal approximation of it. Rounding them through this header would break the split.

} // namespace mc::math
