// Copyright (c) 2026 Softik Inquisitor (https://t.me/softik_inquisitor). SPDX-License-Identifier: CC-BY-NC-SA-4.0 (see LICENSE).
#pragma once

#include "debug_diag.h"

namespace mc {

struct SimTickSample {
	bool active;
	bool longGap, wasFocused;
	float gapMs;
	uint64_t texCrQpc, texUpQpc, presQpc;
	uint32_t texCrCnt, readbacks, fonts;
	TextureCreationPeak peakCreation{};

	bool ShouldProfile(bool focused) const { return active || (longGap && wasFocused && focused); }
};

// [SimThread] The previous Present and the following game tick share one start-to-start interval.
struct SimTickWindow {
	int64_t lastQpc = 0;
	uint32_t prevRb = 0, prevFnt = 0;
	bool wasFocused = false;

	SimTickSample Advance(DiagCounters &dg, int64_t startQpc, int64_t freq, bool focused)
	{
		const uint32_t rb = dg.readbackCnt.load(std::memory_order_relaxed);
		const uint32_t fnt = dg.fontReal.load(std::memory_order_relaxed);
		const bool valid = lastQpc > 0 && freq > 0 && startQpc > lastQpc;
		const float gapMs = valid
			? static_cast<float>(static_cast<double>(startQpc - lastQpc) * 1000.0 / static_cast<double>(freq))
			: 0.0f;
		const SimTickSample sample{
			valid && wasFocused && focused && gapMs < 500.0f, valid && gapMs >= 500.0f, wasFocused, gapMs,
			dg.simTexCrQpc, dg.simTexUpQpc, dg.simPresQpc, dg.simTexCrCnt, rb - prevRb, fnt - prevFnt, dg.simPeakCreation
		};
		// Filtering the sample must never move its costs into the next tick.
		lastQpc = startQpc;
		wasFocused = focused;
		prevRb = rb;
		prevFnt = fnt;
		dg.simTexCrQpc = dg.simTexUpQpc = dg.simPresQpc = 0;
		dg.simTexCrCnt = 0;
		dg.simPeakCreation = {};
		return sample;
	}
};

} // namespace mc
