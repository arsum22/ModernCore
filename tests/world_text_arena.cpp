// Copyright (c) 2026 Softik Inquisitor (https://t.me/softik_inquisitor). SPDX-License-Identifier: CC-BY-NC-SA-4.0 (see LICENSE).
#include "gfx/d3d11_cmd_stream.h"
#include <cstdio>
#include <cstring>

namespace {
using namespace mc::gfx;

struct Arena {
	uint8_t bytes[512]{};
	uint32_t used = 0;
	uint32_t AllocArena(const void *src, uint32_t size)
	{
		if (size > sizeof(bytes) - used) return FrameCmdBuffer::kInvalidArenaOff;
		const uint32_t offset = used;
		if (src) memcpy(bytes + offset, src, size);
		used += size;
		return offset;
	}
	uint8_t *ArenaPtrMut(uint32_t offset) { return bytes + offset; }
};
}

int main()
{
	using namespace mc::gfx;
	WorldTextAnchor anchors[2]{};
	anchors[0].color = 0xff00ff00u;
	anchors[1].labelTextOffset = 2;
	char text[128] = "A\0B";
	Arena frame{};
	CmdWorldTextBatch batch{};
	if (PackWorldTextBatch(frame, batch, anchors, 2u, text, sizeof(text)) || frame.used != 0) {
		std::puts("Failed batch left orphan anchors in the frame arena");
		return 1;
	}
	if (PackWorldTextBatch(frame, batch, anchors, 2u, nullptr, 4u) ||
	    PackWorldTextBatch(frame, batch, anchors, UINT32_MAX, text, 4u)) return 1;
	if (!PackWorldTextBatch(frame, batch, anchors, 2u, text, 4u)) return 1;
	const uint32_t labelOffset = batch.labelTextArenaOff;
	if (batch.anchorCount != 2u || labelOffset != 2u * sizeof(WorldTextAnchor) ||
	    memcmp(frame.bytes + batch.anchorArenaOff, anchors, sizeof(anchors))) return 1;
	text[0] = 'Z';
	if (memcmp(frame.bytes + labelOffset, "A\0B", 4u)) return 1;
	Arena next{};
	if (!PackWorldTextBatch(next, batch, anchors, 1u, nullptr, 0u) ||
	    batch.labelTextArenaOff != FrameCmdBuffer::kInvalidArenaOff) return 1;
	std::puts("world_text_arena: atomic storage and replay copy PASS");
	return 0;
}
