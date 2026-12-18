// Copyright (c) 2026 Softik Inquisitor (https://t.me/softik_inquisitor). SPDX-License-Identifier: CC-BY-NC-SA-4.0 (see LICENSE).
#include "gfx/front_buffer.h"
#include "gfx/surface_dc.h"

#include <cstdio>

#pragma comment(lib, "gdi32.lib")

static bool CheckDcRetry()
{
	HDC dc = nullptr;
	HBITMAP bmp = nullptr;
	void *bits = nullptr;
	const HRESULT failed = mc::gfx::EnsureSurfaceDc(dc, bmp, bits, 0, 2);
	const bool clean = FAILED(failed) && !dc && !bmp && !bits;
	const HRESULT retry = mc::gfx::EnsureSurfaceDc(dc, bmp, bits, 3, 2);
	const bool ready = SUCCEEDED(retry) && dc && bmp && bits && GetCurrentObject(dc, OBJ_BITMAP) == bmp;
	const bool reused = ready && SUCCEEDED(mc::gfx::EnsureSurfaceDc(dc, bmp, bits, 3, 2)) && GetCurrentObject(dc, OBJ_BITMAP) == bmp;
	if (dc) DeleteDC(dc);
	if (bmp) DeleteObject(bmp);
	return clean && ready && reused;
}

namespace {
struct Adapter {
	HRESULT GetAdapterDisplayMode(UINT index, D3DDISPLAYMODE *mode)
	{
		if (index != 1) return D3DERR_NOTAVAILABLE;
		*mode = {2560, 1440, 165, D3DFMT_X8R8G8B8};
		return D3D_OK;
	}
};
}

int main()
{
	using namespace mc::gfx;
	int failures = 0;
	auto check = [&](bool ok, const char *name) {
		if (!ok) { ++failures; std::printf("FAIL %s\n", name); }
	};
	Adapter adapter;
	D3DDISPLAYMODE mode{};
	check(ReadDisplayMode(&adapter, 1, 0, &mode) == D3D_OK &&
	      mode.Width == 2560 && mode.Height == 1440 && mode.RefreshRate == 165, "desktop mode for windowed screenshot");
	check(ReadDisplayMode(&adapter, 0, 0, &mode) == D3DERR_NOTAVAILABLE, "adapter query failure");
	check(ReadDisplayMode(&adapter, 1, 1, &mode) == D3DERR_INVALIDCALL, "invalid swap chain");
	check(ReadDisplayMode(&adapter, 1, 0, nullptr) == D3DERR_INVALIDCALL, "null output");

	uint32_t src[6] = {1, 2, 99, 3, 4, 99};
	uint32_t dst[20];
	for (auto &v : dst) v = 42;
	FrontBufferView from{reinterpret_cast<uint8_t *>(src), sizeof(src), 2, 2, 12};
	FrontBufferView to{reinterpret_cast<uint8_t *>(dst), sizeof(dst), 4, 4, 20};
	check(CopyFrontBuffer(from, to, {1, 1, 3, 3}) && dst[6] == 1 && dst[12] == 4, "window offset and padded rows");
	check(dst[0] == 0 && dst[18] == 0, "no stale margins on reused surfaces");
	check(CopyFrontBuffer(from, to, {-1, -1, 1, 1}) && dst[0] == 4 && dst[1] == 0, "window clipped on top left");
	check(CopyFrontBuffer(from, to, {3, 3, 5, 5}) && dst[18] == 1 && dst[0] == 0, "window clipped on bottom right");
	check(CopyFrontBuffer(from, to, {0, 0, 4, 4}) && dst[0] == 1 && dst[3] == 2 &&
	      dst[15] == 3 && dst[18] == 4, "scaled borderless game fills display");
	to.bytes = 4;
	check(!CopyFrontBuffer(from, to, {0, 0, 2, 2}), "short destination rejected");
	to = {reinterpret_cast<uint8_t *>(dst), sizeof(dst), 2, 2, 8};
	check(CopyFrontBuffer(from, to, {0, 0, 2, 2}) && dst[0] == 1 && dst[1] == 2 && dst[2] == 3 && dst[3] == 4,
	      "game-size capture stays pixel exact");
	check(!NeedsReadbackConversion(D3DFMT_X8R8G8B8, true), "XRGB textures can read back directly into their CPU buffer");
	check(!NeedsReadbackConversion(D3DFMT_X8B8G8R8, true), "XBGR textures preserve their native GPU channel order");
	check(CanReadFrontBufferDirect(D3DFMT_X8R8G8B8, D3DFMT_A8R8G8B8, 4, 3, 4, 3) &&
	      !CanReadFrontBufferDirect(D3DFMT_X8B8G8R8, D3DFMT_X8R8G8B8, 4, 3, 4, 3) &&
	      !CanReadFrontBufferDirect(D3DFMT_X8R8G8B8, D3DFMT_X8R8G8B8, 4, 3, 5, 3),
	      "only matching BGRA layouts and dimensions can bypass the front buffer copy");
	uint8_t xbgr[20]{ 1, 2, 3, 0, 5, 6, 7, 0, 9, 10, 11, 0, 13, 14, 15, 0, 17, 18, 19, 0 };
	uint8_t dib[20]{};
	TransferXrgbGdiRow(dib, xbgr, 5, true);
	check(dib[0] == 3 && dib[2] == 1 && dib[3] == 255 && dib[16] == 19 && dib[18] == 17 &&
	      dib[19] == 255 && xbgr[0] == 1, "XBGR to GDI swaps red and blue for vector and tail pixels");
	TransferXrgbGdiRow(dib, dib, 5, true);
	check(dib[0] == 1 && dib[2] == 3 && dib[3] == 255 && dib[16] == 17 && dib[18] == 19,
	      "GDI to XBGR supports in-place channel conversion");
	TransferXrgbGdiRow(dib, xbgr, 5, false);
	check(dib[0] == 1 && dib[2] == 3 && dib[3] == 255 && dib[19] == 255,
	      "XRGB keeps native channel order and forces opaque alpha at the GDI boundary");
	check(!NeedsReadbackConversion(D3DFMT_A8R8G8B8, false), "native BGRA textures read back directly");
	check(NeedsReadbackConversion(D3DFMT_R5G6B5, true) &&
	      NeedsReadbackConversion(D3DFMT_R8G8B8, true), "packed textures retain their conversion path");
	check(CheckDcRetry(), "failed DIB creation leaves no half-initialized DC and can be retried");
	uint8_t source[48]{}, output[48]{};
	for (unsigned i = 0; i < 48; ++i) source[i] = static_cast<uint8_t>(i);
	for (unsigned row = 0; row < 2; ++row)
		TransferXrgbGdiRow(output + 1 + row * 24, source + 1 + row * 24, 5, true);
	bool guarded = true;
	for (unsigned i = 0; i < 48; ++i) {
		const unsigned offset = i % 24;
		if (offset == 0 || offset > 20) guarded &= output[i] == 0;
		else {
			const unsigned channel = (offset - 1) % 4;
			guarded &= output[i] == (channel == 3 ? 255u : source[i + 2 - 2 * channel]);
		}
	}
	check(guarded, "unaligned two-row XBGR read preserves padding, order and alpha");
	return failures;
}
