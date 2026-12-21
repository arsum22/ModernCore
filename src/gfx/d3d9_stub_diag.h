// Copyright (c) 2026 Softik Inquisitor (https://t.me/softik_inquisitor). SPDX-License-Identifier: CC-BY-NC-SA-4.0 (see LICENSE).
#pragma once

#include <atomic>
#include <stdint.h>

#include "../core/log.h"

namespace mc::gfx {

// D3D9 entry points the bridge accepts but does not implement. Returning D3D_OK is the compatible
// answer (a plugin that probes them keeps running), but the caller silently gets nothing done:
// ProcessVertices leaves the destination buffer holding its input, a palette is never applied, a
// user clip plane never clips. Nothing in the log said so, so "my effect/palette/clip plane does
// not work" reports had no trace to follow. One line per entry point, ever.
enum class D3D9IgnoredCall : uint8_t {
	kProcessVertices            = 0u,
	kSetSoftwareVertexProcessing = 1u,
	kSetClipPlane               = 2u,
	kSetPaletteEntries          = 3u,
};

inline const char *D3D9IgnoredCallNote(D3D9IgnoredCall call)
{
	switch (call) {
	case D3D9IgnoredCall::kProcessVertices:
		return "ProcessVertices() is ignored - the destination vertex buffer keeps its input data "
		       "(the bridge has no software vertex processing)";
	case D3D9IgnoredCall::kSetSoftwareVertexProcessing:
		return "SetSoftwareVertexProcessing() is ignored - the bridge always runs hardware vertex processing";
	case D3D9IgnoredCall::kSetClipPlane:
		return "SetClipPlane() is ignored - user clip planes are not applied";
	case D3D9IgnoredCall::kSetPaletteEntries:
		return "SetPaletteEntries() is ignored - palette entries are not applied to paletted textures";
	}
	return "unknown ignored D3D9 call";
}

// Exactly one log line per entry point across the process, including when two threads hit the same
// stub for the first time: the bit is claimed with fetch_or, so the winner is unique.
struct D3D9IgnoredCallLog {
	std::atomic<uint32_t> claimed{ 0u };

	bool Claim(D3D9IgnoredCall call)
	{
		const uint32_t bit = 1u << static_cast<uint32_t>(call);
		return (claimed.fetch_or(bit, std::memory_order_acq_rel) & bit) == 0u;
	}

	// Call from a stub: logs once, returns whether this call was the one that reported it.
	bool Note(D3D9IgnoredCall call)
	{
		if (!Claim(call)) return false;
		LogWarn("D3D9 stub: %s", D3D9IgnoredCallNote(call));
		return true;
	}
};

// One mask for the whole process: every stub reports itself exactly once, no matter which thread.
inline D3D9IgnoredCallLog &D3D9IgnoredCalls()
{
	static D3D9IgnoredCallLog log;
	return log;
}

} // namespace mc::gfx
