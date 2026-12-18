// Copyright (c) 2026 Softik Inquisitor (https://t.me/softik_inquisitor). SPDX-License-Identifier: CC-BY-NC-SA-4.0 (see LICENSE).
#pragma once

#include "xrgb_pixels.h"

#include <algorithm>
#include <d3d9.h>
#include <stdint.h>
#include <string.h>

namespace mc::gfx {

inline bool NeedsReadbackConversion(D3DFORMAT format, bool needsCpuConversion)
{
	// XRGB needs opaque alpha on upload, but its readback already has the CPU buffer's byte layout.
	return needsCpuConversion && !IsXrgbFormat(format);
}

inline bool CanReadFrontBufferDirect(D3DFORMAT src, D3DFORMAT dst, UINT srcW, UINT srcH, UINT dstW, UINT dstH)
{
	const bool srcBgra = src == D3DFMT_A8R8G8B8 || src == D3DFMT_X8R8G8B8;
	const bool dstBgra = dst == D3DFMT_A8R8G8B8 || dst == D3DFMT_X8R8G8B8;
	return srcBgra && dstBgra && srcW == dstW && srcH == dstH;
}

inline bool UsePresentedColor(bool frontBuffer, bool mainTarget, bool writtenThisFrame, bool replaySuppressed)
{
	// Present queues device state immediately. Flushing it before the first color write discards the resolved HUD.
	return frontBuffer || (mainTarget && !writtenThisFrame && !replaySuppressed);
}

template<class Adapter>
HRESULT ReadDisplayMode(Adapter *parent, UINT adapter, UINT swapChain, D3DDISPLAYMODE *out)
{
	// Windowed clients size their F8 surface from the adapter mode, independently of the game resolution.
	if (!parent || swapChain != 0 || !out) return D3DERR_INVALIDCALL;
	return parent->GetAdapterDisplayMode(adapter, out);
}

struct FrontBufferView {
	uint8_t *data;
	size_t bytes;
	uint32_t width, height, pitch;

	bool Valid() const
	{
		return data && width && height && width <= pitch / 4u && height <= bytes / pitch;
	}
};

inline bool CopyFrontBuffer(const FrontBufferView &src, const FrontBufferView &dst, RECT client)
{
	if (!src.Valid() || !dst.Valid()) return false;
	const int64_t w = static_cast<int64_t>(client.right) - client.left;
	const int64_t h = static_cast<int64_t>(client.bottom) - client.top;
	if (w <= 0 || h <= 0) return false;
	const LONG left = (std::max)(0L, client.left), top = (std::max)(0L, client.top);
	const LONG right = (std::min)(static_cast<LONG>(dst.width), client.right);
	const LONG bottom = (std::min)(static_cast<LONG>(dst.height), client.bottom);
	// The proxy owns only the game image. Recycled scratch surfaces may contain old pixels outside it.
	if (left || top || right != static_cast<LONG>(dst.width) || bottom != static_cast<LONG>(dst.height))
		memset(dst.data, 0, static_cast<size_t>(dst.pitch) * dst.height);
	if (right <= left || bottom <= top) return true;

	for (LONG y = top; y < bottom; ++y) {
		const size_t sy = static_cast<size_t>(((int64_t(y) - client.top) * src.height + src.height / 2u) / h);
		const auto *in = src.data + sy * src.pitch;
		auto *out = dst.data + static_cast<size_t>(y) * dst.pitch;
		if (w == src.width) {
			memcpy(out + left * 4u, in + static_cast<size_t>(int64_t(left) - client.left) * 4u,
			       static_cast<size_t>(right - left) * 4u);
		} else {
			for (LONG x = left; x < right; ++x) {
				const size_t sx = static_cast<size_t>(((int64_t(x) - client.left) * src.width + src.width / 2u) / w);
				memcpy(out + x * 4u, in + sx * 4u, 4u);
			}
		}
	}
	return true;
}

} // namespace mc::gfx
