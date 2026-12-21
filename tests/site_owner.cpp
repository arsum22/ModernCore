// Copyright (c) 2026 Softik Inquisitor (https://t.me/softik_inquisitor). SPDX-License-Identifier: CC-BY-NC-SA-4.0 (see LICENSE).
#include "core/site_owner.h"

#include <cstdint>
#include <cstdio>
#include <cstring>

using mc::ProbeSite;
using mc::SiteShape;
using mc::SiteShapeNote;

static int failures;
static void Check(bool value, const char *message)
{
	if (!value) { ++failures; std::printf("FAIL %s\n", message); }
}

int main()
{
	alignas(8) uint8_t site[8] = {};

	// Vanilla call site: E8 rel32. Nothing to report, the patch path is the normal one.
	site[0] = 0xE8; site[1] = 0x10; site[2] = 0; site[3] = 0; site[4] = 0;
	Check(ProbeSite(site, sizeof(site)).shape == SiteShape::kCall, "vanilla E8 is a call");
	Check(ProbeSite(site, sizeof(site)).target == 0, "a call site has no jump target");

	// Somebody already redirected it: E9 rel32 to +0x40 from the instruction end.
	site[0] = 0xE9; site[1] = 0x40; site[2] = 0; site[3] = 0; site[4] = 0;
	{
		const auto probe = ProbeSite(site, sizeof(site));
		Check(probe.shape == SiteShape::kJump, "E9 is an existing redirect");
		Check(probe.target == reinterpret_cast<uintptr_t>(site) + 5 + 0x40, "target follows the rel32");
	}

	// Negative displacement must sign-extend, not zero-extend.
	site[1] = 0xF0; site[2] = 0xFF; site[3] = 0xFF; site[4] = 0xFF;
	{
		const auto probe = ProbeSite(site, sizeof(site));
		Check(probe.target == reinterpret_cast<uintptr_t>(site) + 5 - 16, "backward rel32 sign-extends");
	}

	// Win32 hotpatch stub: reported as such, with no target (the far jump sits before the entry).
	site[0] = 0xEB; site[1] = 0xF9;
	Check(ProbeSite(site, sizeof(site)).shape == SiteShape::kHotpatch, "EB F9 is a hotpatch stub");
	Check(ProbeSite(site, sizeof(site)).target == 0, "a hotpatch stub hides its target");

	// A foreign hook that is not a plain jump (push/ret, 6-byte or longer) must not be guessed at.
	site[0] = 0x68; site[1] = 0x00;
	Check(ProbeSite(site, sizeof(site)).shape == SiteShape::kOther, "unknown opcode is not a jump");

	// Truncated reads are reported, never trusted.
	Check(ProbeSite(site, 1).shape == SiteShape::kUnreadable, "one byte is unreadable");
	Check(ProbeSite(nullptr, 8).shape == SiteShape::kUnreadable, "null is unreadable");
	site[0] = 0xE9;
	Check(ProbeSite(site, 3).shape == SiteShape::kUnreadable, "an E9 without its rel32 is unreadable");

	// Every shape explains itself in a distinct sentence: a log line that reads like another one
	// is no better than no line at all.
	const SiteShape all[] = { SiteShape::kCall, SiteShape::kJump, SiteShape::kHotpatch,
	                          SiteShape::kOther, SiteShape::kUnreadable };
	for (const SiteShape a : all) {
		const char *na = SiteShapeNote(a);
		Check(na && na[0], "every shape has a note");
		for (const SiteShape b : all) {
			if (a == b) continue;
			Check(std::strcmp(na, SiteShapeNote(b)) != 0, "notes are distinct");
		}
	}

	if (!failures) std::puts("Site occupancy: PASS");
	return failures ? 1 : 0;
}
