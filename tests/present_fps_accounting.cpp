// Copyright (c) 2026 Softik Inquisitor (https://t.me/softik_inquisitor). SPDX-License-Identifier: CC-BY-NC-SA-4.0 (see LICENSE).
#include <dxgi.h>
#include "gfx/present_fps_accounting.h"

#include <cstdio>

int main()
{
	using mc::gfx::PresentFpsAccounting;
	PresentFpsAccounting stats{};
	if (stats.Record(DXGI_STATUS_OCCLUDED, 1) != 0 || stats.submitted != 0 ||
	    stats.Record(S_OK, 10) != 0 || stats.submitted != 1 ||
	    stats.Record(DXGI_ERROR_WAS_STILL_DRAWING, 11) != 0 ||
	    stats.Record(DXGI_ERROR_DEVICE_REMOVED, 12) != 0 ||
	    stats.Record(E_FAIL, 13) != 0 || stats.submitted != 1 ||
	    stats.Record(S_OK, 20) != 10 || stats.submitted != 2 || stats.attempts != 6) {
		std::puts("FAIL: issue #57 rejected presents must not inflate FPS or split frame intervals");
		return 1;
	}
	stats.ResetWindow();
	if (stats.submitted != 0 || stats.attempts != 0 || stats.Record(S_OK, 30) != 10) return 1;
	stats.ResetWindow();
	for (int64_t i = 31; i <= 120; ++i) {
		if (stats.Record(DXGI_STATUS_OCCLUDED, i) != 0) return 1;
	}
	if (stats.submitted != 0 || stats.attempts != 90) return 1;
	stats.ResetWindow();
	if (stats.Record(S_OK, 121) != 91 || stats.submitted != 1 || stats.attempts != 1) return 1;
	stats = {};
	if (stats.Record(S_OK, 500) != 0 || stats.submitted != 1) return 1;
	std::puts("present_fps_accounting: issue #57 passed");
}
