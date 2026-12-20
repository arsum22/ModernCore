// Copyright (c) 2026 Softik Inquisitor (https://t.me/softik_inquisitor). SPDX-License-Identifier: CC-BY-NC-SA-4.0 (see LICENSE).
#include "retained/stage_counter.h"

int main()
{
	using mc::retained::StageCounter;
	StageCounter batch{0u, 3u};
	StageCounter empty{};
	if (empty.CanStage(1)) return 1;
	for (uint64_t frame = 0; frame < 100000u; frame += 3) {
		for (uint32_t i = 0; i < 3; ++i) {
			if (!batch.CanStage(frame) || batch.count != i) return 1;
			++batch.count;
		}
		if (batch.CanStage(frame) || batch.count != 3) return 1;
		if (batch.CanStage(frame + 1) || batch.count || batch.CanStage(frame + 2)) return 1;
		batch.Reset();
		if (!batch.CanStage(frame + 2) || batch.count) return 1;
	}
	return 0;
}
