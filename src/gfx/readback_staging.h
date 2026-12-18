// Copyright (c) 2026 Softik Inquisitor (https://t.me/softik_inquisitor). SPDX-License-Identifier: CC-BY-NC-SA-4.0 (see LICENSE).
#pragma once

#include <dxgiformat.h>
#include <stdint.h>

namespace mc::gfx {

struct ReadbackFootprint {
	uint32_t width;
	uint32_t height;
	uint32_t rows;

	bool Fits(const ReadbackFootprint &other) const
	{
		return width >= other.width && height >= other.height;
	}
};

inline ReadbackFootprint GetReadbackFootprint(DXGI_FORMAT format, uint32_t w, uint32_t h)
{
	const bool bc = (format >= DXGI_FORMAT_BC1_TYPELESS && format <= DXGI_FORMAT_BC5_SNORM) ||
	                (format >= DXGI_FORMAT_BC6H_TYPELESS && format <= DXGI_FORMAT_BC7_UNORM_SRGB);
	if (!bc) return { w, h, h };
	// BC mips below 4x4 still occupy one full block, and a standalone staging texture must be block aligned.
	return { (w + 3u) & ~3u, (h + 3u) & ~3u, (h + 3u) / 4u };
}

} // namespace mc::gfx
