// Copyright (c) 2026 Softik Inquisitor (https://t.me/softik_inquisitor). SPDX-License-Identifier: CC-BY-NC-SA-4.0 (see LICENSE).
#include "gfx/presenter_pace_policy.h"
#include <cstdio>

int main()
{
	using mc::gfx::ReplayBlockTrace;
	ReplayBlockTrace t{};
	if (t.current || t.Previous(1) != UINT32_MAX) return 1;
	t.current |= ReplayBlockTrace::Surface;
	t.current |= ReplayBlockTrace::Texture;
	t.Submitted(4671, false, true, true, false);
	t.current |= ReplayBlockTrace::Buffer;
	if (t.Previous(4672) != (ReplayBlockTrace::Surface | ReplayBlockTrace::Texture) ||
	    t.current != ReplayBlockTrace::Buffer || t.Previous(4673) != UINT32_MAX) {
		puts("FAIL previous and current replay blockers collapsed");
		return 2;
	}
	t.Submitted(4672, true, false, false, true);
	if (t.current || t.Previous(4673) != (ReplayBlockTrace::Buffer | ReplayBlockTrace::Menu |
	    ReplayBlockTrace::NoView | ReplayBlockTrace::Incomplete | ReplayBlockTrace::Minimized)) return 3;
	t.Submitted(4673, false, true, true, false);
	if (t.Previous(4674) != 0) return 4;
	puts("PASS distinct replay block reasons, previous submission and gap");
}
