// Copyright (c) 2026 Softik Inquisitor (https://t.me/softik_inquisitor). SPDX-License-Identifier: CC-BY-NC-SA-4.0 (see LICENSE).
#include "core/sim_tick_diagnostics.h"
#include "core/stall_progress.h"
#include <cstdio>

namespace {
bool Gap(int64_t ms, bool before, bool after)
{
	mc::DiagCounters d{};
	mc::SimTickWindow window{};
	window.Advance(d, 1000, 1000, before);
	d.simTexCrCnt = 13;
	const auto gap = window.Advance(d, 1000 + ms, 1000, after);
	const auto resumed = window.Advance(d, 1010 + ms, 1000, after);
	return gap.active == (before && after && ms < 500) && gap.longGap == (ms >= 500) &&
	       gap.wasFocused == before && gap.texCrCnt == 13 && resumed.texCrCnt == 0 &&
	       resumed.active == after && !resumed.longGap;
}

bool Progress()
{
	mc::StallProgress p;
	const auto boot = p.Sample(7800u);
	if (boot.started || boot.renderAge != -1 || boot.attemptAge != -1 || boot.acceptedAge != -1) return false;
	p.SimBeat();
	p.RenderBeat(10000u);
	p.Present(9995u, 12u, true, true);
	p.Present(10005u, 13u, false, false);
	const auto live = p.Sample(10020u);
	if (!live.started || live.renderAge != 20 || live.attemptAge != 15 || live.acceptedAge != 25 ||
	    live.acceptedFrame != 12u || !live.replay) return false;
	const auto stalled = p.Sample(22020u);
	if (stalled.acceptedAge != 12025 || stalled.renderAge != 12020) return false;
	p.Reset();
	const auto fresh = p.Sample(22021u);
	if (fresh.started || fresh.acceptedFrame != 0u || fresh.acceptedAge != -1) return false;
	p.RenderBeat(0xfffffff0u);
	p.Present(0xfffffff5u, 55u, false, true);
	const auto wrap = p.Sample(10u);
	return wrap.renderAge == 26 && wrap.acceptedAge == 21 && !wrap.replay && wrap.acceptedFrame == 55u;
}
}

int main()
{
	const bool gaps = Gap(499, true, true) && Gap(500, true, true) && Gap(501, true, true) &&
	                  Gap(8000, false, true) && Gap(12000, true, false) && Gap(10000, false, false);
	const bool progress = Progress();
	std::printf("Stall diagnostics: boundary and focus=%d render progress=%d\n", gaps, progress);
	return gaps && progress ? 0 : 1;
}
