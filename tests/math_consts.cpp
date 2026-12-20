// Copyright (c) 2026 Softik Inquisitor. SPDX-License-Identifier: CC-BY-NC-SA-4.0 (see LICENSE).
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <initializer_list>
#include "core/math_consts.h"

using namespace mc::math;

static int failures;
static void Check(bool value, const char *message)
{
	if (!value) { ++failures; std::printf("FAIL %s\n", message); }
}

static uint32_t Bits(float v)
{
	uint32_t out = 0;
	std::memcpy(&out, &v, sizeof(out));
	return out;
}

int main()
{
	// The three values every call site reduces angles with, pinned to their exact bit patterns so a
	// future "close enough" literal cannot slip back in (issue #183).
	Check(Bits(kPi) == 0x40490FDBu, "kPi is the correctly rounded float");
	Check(Bits(kHalfPi) == 0x3FC90FDBu, "kHalfPi is exactly kPi / 2");
	Check(Bits(kTwoPi) == 0x40C90FDBu, "kTwoPi is exactly 2 * kPi");

	// The two derived reciprocals must be computed, not typed: 1.0f / kTwoPi rounds to the same bits
	// as the literal that was hand-written in three translation units.
	Check(Bits(kInvTwoPi) == 0x3E22F983u, "kInvTwoPi is 1 / kTwoPi");
	Check(Bits(kInvTwoPi) == Bits(1.0f / kTwoPi), "kInvTwoPi is the float division result");
	Check(Bits(kTwoOverPi) == 0x3F22F983u, "kTwoOverPi is 2 / kPi");
	Check(Bits(kTwoOverPi) == Bits(2.0f / kPi), "kTwoOverPi is the float division result");

	// Degree conversions. The rad->deg value is the trap: 180.0f / kPi evaluated in float gives
	// 0x42652EE0, one ULP below the correctly rounded constant, so it is computed in double here and
	// the difference is asserted instead of trusted.
	Check(Bits(kRadToDeg) == 0x42652EE1u, "kRadToDeg is the correctly rounded 57.29577951f");
	Check(Bits(kDegToRad) == 0x3C8EFA35u, "kDegToRad is the correctly rounded 0.017453292f");
	Check(Bits(kRadToDeg) != Bits(180.0f / kPi), "float division of 180 by kPi is one ULP low");
	Check(kRadToDeg - (180.0f / kPi) > 0.0f, "and it is low, not high");
	Check(kDegToRad * kRadToDeg > 0.999999f && kDegToRad * kRadToDeg < 1.000001f,
	      "the two conversions invert each other");

	// The bug this header removes: the HBAO hemisphere constant carried 1.5707963 instead of
	// 1.57079632679 and FastAcos in the same shader carried the same literal, both one ULP low.
	// Documented as an assertion so the size of the old error is checkable, not folklore.
	{
		const float oneUlpLow = 1.5707963f;  // expected-bad: pinned on purpose, see pi_scan.py
		Check(Bits(oneUlpLow) == 0x3FC90FDAu, "the old hbao literal was 0x3FC90FDA");
		Check(Bits(oneUlpLow) != Bits(kHalfPi), "and it was not the same float as kHalfPi");
		Check(kHalfPi - oneUlpLow > 0.0f, "the old literal was low, not high");
		Check(kHalfPi - oneUlpLow < 1.2e-7f, "the difference is one ULP, not more");
	}

	// Identities that must hold in float arithmetic for the range-reduction loops that use them.
	Check(kHalfPi < kPi && kPi < kTwoPi, "the constants are ordered");
	Check(kTwoPi * 0.5f == kPi, "half of kTwoPi is kPi");
	Check(kPi * kInvTwoPi == 0.5f, "kPi * kInvTwoPi is 0.5");

	// Double twin stays double (used where an angle is reduced without a float round trip).
	Check(kPiD > 3.14159265358979 && kPiD < 3.14159265358980, "kPiD has double precision");
	Check(static_cast<float>(kPiD) == kPi, "kPiD narrows to kPi");

	if (!failures) std::puts("Math constants: PASS");
	return failures ? 1 : 0;
}
