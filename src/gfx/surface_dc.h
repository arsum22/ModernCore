// Copyright (c) 2026 Softik Inquisitor (https://t.me/softik_inquisitor). SPDX-License-Identifier: CC-BY-NC-SA-4.0 (see LICENSE).
#pragma once

#include <windows.h>

namespace mc::gfx {

inline HRESULT EnsureSurfaceDc(HDC &dc, HBITMAP &bitmap, void *&bits, UINT width, UINT height)
{
	if (dc) return S_OK;
	BITMAPINFO bmi{};
	bmi.bmiHeader.biSize = sizeof(BITMAPINFOHEADER);
	bmi.bmiHeader.biWidth = static_cast<LONG>(width);
	bmi.bmiHeader.biHeight = -static_cast<LONG>(height);
	bmi.bmiHeader.biPlanes = 1;
	bmi.bmiHeader.biBitCount = 32;
	bmi.bmiHeader.biCompression = BI_RGB;
	HDC nextDc = CreateCompatibleDC(nullptr);
	if (!nextDc) return E_FAIL;
	void *nextBits = nullptr;
	HBITMAP nextBmp = CreateDIBSection(nextDc, &bmi, DIB_RGB_COLORS, &nextBits, nullptr, 0);
	// Keep the cached DC empty on failure so a later GetDC can retry after memory pressure.
	if (!nextBmp || !nextBits || !SelectObject(nextDc, nextBmp)) {
		DeleteDC(nextDc);
		if (nextBmp) DeleteObject(nextBmp);
		return E_FAIL;
	}
	dc = nextDc;
	bitmap = nextBmp;
	bits = nextBits;
	return S_OK;
}

} // namespace mc::gfx
