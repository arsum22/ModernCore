// Copyright (c) 2026 Softik Inquisitor (https://t.me/softik_inquisitor). SPDX-License-Identifier: CC-BY-NC-SA-4.0 (see LICENSE).
#pragma once

#include <stdint.h>

namespace mc::retained {

// Health bars have no Begin hook. A batch left by another frame means End was missed.
// Leave drawing to the client until an actual End re-establishes the boundary.
struct StageCounter {
	uint32_t count = 0;
	uint32_t capacity = 0;
	uint64_t frame = UINT64_MAX;
	bool native = false;

	bool CanStage(uint64_t current)
	{
		if (frame != current) {
			if (count) native = true;
			count = 0;
			frame = current;
		}
		return !native && count < capacity;
	}

	void Reset() { count = 0; native = false; frame = UINT64_MAX; }
};

} // namespace mc::retained
