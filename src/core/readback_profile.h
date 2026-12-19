// Copyright (c) 2026 Softik Inquisitor (https://t.me/softik_inquisitor). SPDX-License-Identifier: CC-BY-NC-SA-4.0 (see LICENSE).
#pragma once

#include <stdint.h>

namespace mc {

// [RenderThread] Returned with the pixels when the synchronous readback finishes.
struct ReadbackTimes {
	int64_t beforeCopy = 0;
	int64_t mapBegin = 0;
	int64_t mapEnd = 0;
};

enum class ReadbackKind : uint8_t { Surface, Vertex, Index };

struct ReadbackProfile {
	uint32_t count = 0;
	float totalMs = 0, beforeCopyMs = 0, mapMs = 0, worstMs = 0;
	uint32_t vertex = 0, index = 0, failed = 0, untimedMap = 0;
};

struct FrameReadbacks {
	uint64_t frame = 0;
	uint32_t count = 0;
	int64_t total = 0, beforeCopy = 0, map = 0, worst = 0;
	uint32_t vertex = 0, index = 0, failed = 0, untimedMap = 0;

	void Record(uint64_t id, int64_t start, int64_t finish, const ReadbackTimes &t,
	            ReadbackKind kind = ReadbackKind::Surface, bool ok = true)
	{
		if (finish < start) return;
		if (frame != id) {
			*this = {};
			frame = id;
		}
		++count;
		vertex += kind == ReadbackKind::Vertex;
		index += kind == ReadbackKind::Index;
		failed += !ok;
		total += finish - start;
		if (finish - start > worst) worst = finish - start;
		if (start <= t.beforeCopy && t.beforeCopy <= t.mapBegin && t.mapBegin <= t.mapEnd && t.mapEnd <= finish) {
			beforeCopy += t.beforeCopy - start;
			map += t.mapEnd - t.mapBegin;
		} else ++untimedMap;
	}

	ReadbackProfile Sample(uint64_t id, double msPerTick) const
	{
		if (frame != id) return {};
		return {count, static_cast<float>(total * msPerTick), static_cast<float>(beforeCopy * msPerTick),
		        static_cast<float>(map * msPerTick), static_cast<float>(worst * msPerTick),
		        vertex, index, failed, untimedMap};
	}
};

} // namespace mc
