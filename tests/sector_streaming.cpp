// Copyright (c) 2026 Softik Inquisitor (https://t.me/softik_inquisitor). SPDX-License-Identifier: CC-BY-NC-SA-4.0 (see LICENSE).
#include "sim/renderer_opt.h"
#include <cstdio>

int main()
{
	int failures = 0;
	for (unsigned mask = 0; mask < 32; ++mask) {
		const bool nearOrFacing = (mask & 1) != 0;
		const bool loaded = (mask & 2) != 0;
		const bool occluded = (mask & 4) != 0;
		const bool priority = (mask & 8) != 0;
		const int pending = (mask & 16) ? 1 : 0;
		// GTA 1.0 US ScanSectorList, 0x554987..0x5549B9. Occlusion jumps to the queue check.
		const bool urgent = nearOrFacing && !loaded && !occluded;
		const bool expected = urgent || (nearOrFacing && loaded) || !priority || !pending;
		uint8_t flag = priority;
		const bool request = mc::sim::ShouldRequestSectorModel(nearOrFacing, loaded, occluded, flag, pending);
		if (request != expected || flag != (priority || urgent)) {
			printf("FAIL near=%d loaded=%d occluded=%d priority=%d pending=%d request=%d flag=%d\n",
			       nearOrFacing, loaded, occluded, priority, pending, request, flag);
			++failures;
		}
	}
	printf("sector_streaming: 32 cases, failures=%d\n", failures);
	return failures != 0;
}
