// Copyright (c) 2026 Softik Inquisitor (https://t.me/softik_inquisitor). SPDX-License-Identifier: CC-BY-NC-SA-4.0 (see LICENSE).
#pragma once

#include "../core/rw_types.h"
#include "../gfx/retained_gpu.h"

#include <emmintrin.h>

namespace mc::retained {

inline void PackIm3DVertices(const rw::RwIm3DVertex *src, gfx::WorldIm3DVertex *dst, uint32_t count,
                             const rw::RwMatrix *ltm, float zBias, uint32_t motionId)
{
	static_assert(sizeof(gfx::WorldIm3DVertex) == 32);
	static_assert(offsetof(gfx::WorldIm3DVertex, posW) == 0);
	static_assert(offsetof(gfx::WorldIm3DVertex, bgra) == 12);
	static_assert(offsetof(gfx::WorldIm3DVertex, u) == 16);
	static_assert(offsetof(gfx::WorldIm3DVertex, v) == 20);
	static_assert(offsetof(gfx::WorldIm3DVertex, zBias) == 24);
	static_assert(offsetof(gfx::WorldIm3DVertex, motionId) == 28);
	static_assert(offsetof(rw::RwIm3DVertex, v) == offsetof(rw::RwIm3DVertex, u) + 4);
	static_assert(sizeof(rw::RwMatrix) == 64);
	static_assert(offsetof(rw::RwMatrix, right) == 0 && offsetof(rw::RwMatrix, up) == 16 &&
	              offsetof(rw::RwMatrix, at) == 32 && offsetof(rw::RwMatrix, pos) == 48);
	if (!count) return;
	if (!ltm) {
		for (uint32_t i = 0; i < count; ++i) {
			const auto &s = src[i];
			dst[i] = {{s.x, s.y, s.z}, s.color, s.u, s.v, zBias, motionId};
		}
		return;
	}

	// The fourth word of each RenderWare row is metadata and can contain any bit pattern.
	const auto *matBytes = reinterpret_cast<const uint8_t *>(ltm);
	const __m128i xyzMask = _mm_set_epi32(0, -1, -1, -1);
	const auto row = [&](size_t off) {
		return _mm_castsi128_ps(_mm_and_si128(_mm_loadu_si128(reinterpret_cast<const __m128i *>(matBytes + off)), xyzMask));
	};
	const __m128 right = row(0), up = row(16), at = row(32), pos = row(48);
	const __m128i biasMotion = _mm_unpacklo_epi32(_mm_castps_si128(_mm_set_ss(zBias)),
	                                            _mm_cvtsi32_si128(static_cast<int>(motionId)));
	for (uint32_t i = 0; i < count; ++i) {
		const auto &s = src[i];
		auto &d = dst[i];
		const __m128 xy = _mm_add_ps(_mm_mul_ps(_mm_set1_ps(s.x), right), _mm_mul_ps(_mm_set1_ps(s.y), up));
		const __m128 world = _mm_add_ps(_mm_add_ps(xy, _mm_mul_ps(_mm_set1_ps(s.z), at)), pos);
		const __m128i color = _mm_slli_si128(_mm_cvtsi32_si128(static_cast<int>(s.color)), 12);
		const __m128i uv = _mm_loadl_epi64(reinterpret_cast<const __m128i *>(&s.u));
		_mm_storeu_si128(reinterpret_cast<__m128i *>(&d), _mm_or_si128(_mm_and_si128(_mm_castps_si128(world), xyzMask), color));
		_mm_storeu_si128(reinterpret_cast<__m128i *>(&d.u), _mm_unpacklo_epi64(uv, biasMotion));
	}
}

} // namespace mc::retained
