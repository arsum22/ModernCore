// Copyright (c) 2026 Softik Inquisitor (https://t.me/softik_inquisitor). SPDX-License-Identifier: CC-BY-NC-SA-4.0 (see LICENSE).
#pragma once

#include <atomic>
#include <stdint.h>

namespace mc {

inline std::atomic<bool> g_manualTrace{false}; // [Atomic: SimThread -> RenderThread]

struct DebugSkinCapture {
	uint32_t accepted = 0, native = 0, empty = 0, failedItems = 0, bones = 0;
	uint32_t alphaZero = 0, noIndices = 0, geometryFallback = 0, poseFallback = 0, textureFallback = 0, offscreenNative = 0;
	uint32_t emptyVerts = 0, emptyBones = 0;

	void Empty(uint32_t verts, uint32_t boneCount)
	{
		// Shape of the first empty atomic, without retaining a game pointer or player identifier.
		if (empty++ == 0) {
			emptyVerts = verts;
			emptyBones = boneCount;
		}
	}
};

struct DebugSkinRender {
	uint32_t submitted = 0, culled = 0, rejected = 0;
};

} // namespace mc
