// Copyright (c) 2026 Softik Inquisitor (https://t.me/softik_inquisitor). SPDX-License-Identifier: CC-BY-NC-SA-4.0 (see LICENSE).
#pragma once

#include <d3d9.h>
#include <emmintrin.h>
#include <stdint.h>
#include <string.h>

namespace mc::gfx {

inline bool IsXrgbFormat(D3DFORMAT format)
{
	return format == D3DFMT_X8R8G8B8 || format == D3DFMT_X8B8G8R8;
}

inline void TransferXrgbGdiRow(uint8_t *dst, const uint8_t *src, uint32_t pixels, bool swapRedBlue)
{
	const __m128i opaque = _mm_set1_epi32(static_cast<int>(0xff000000u));
	const __m128i red = _mm_set1_epi32(0x00ff0000);
	const __m128i green = _mm_set1_epi32(0x0000ff00);
	const __m128i blue = _mm_set1_epi32(0x000000ff);
	uint32_t x = 0;
	// A 32-bit GDI DIB always stores blue first and does not preserve the alpha byte.
	for (; pixels - x >= 4u; x += 4u) {
		auto v = _mm_loadu_si128(reinterpret_cast<const __m128i *>(src + x * 4u));
		if (swapRedBlue) {
			v = _mm_or_si128(_mm_and_si128(v, green),
			                 _mm_or_si128(_mm_srli_epi32(_mm_and_si128(v, red), 16),
			                              _mm_slli_epi32(_mm_and_si128(v, blue), 16)));
		}
		_mm_storeu_si128(reinterpret_cast<__m128i *>(dst + x * 4u), _mm_or_si128(v, opaque));
	}
	for (; x < pixels; ++x) {
		uint32_t v = 0;
		memcpy(&v, src + x * 4u, sizeof(v));
		if (swapRedBlue)
			v = (v & 0x0000ff00u) | ((v & 0x00ff0000u) >> 16u) | ((v & 0x000000ffu) << 16u);
		v |= 0xff000000u;
		memcpy(dst + x * 4u, &v, sizeof(v));
	}
}

} // namespace mc::gfx
