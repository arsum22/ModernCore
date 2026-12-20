// Copyright (c) 2026 Softik Inquisitor (https://t.me/softik_inquisitor). SPDX-License-Identifier: CC-BY-NC-SA-4.0 (see LICENSE).
#pragma once

#include "../core/rw_types.h"
#include "../gfx/retained_gpu.h"

#include <emmintrin.h>

namespace mc::retained {

inline void PackIm3DVertices(const rw::RwIm3DVertex *src, gfx::WorldIm3DVertex *dst, uint32_t count,
                             const rw::RwMatrix *ltm, float zBias, uint32_t motionId)
{
	static_assert(offsetof(gfx::WorldIm3DVertex, u) == 16);
	if (!count) return;
	if (!ltm) {
		for (uint32_t i = 0; i < count; ++i) {
			const auto &s = src[i];
			dst[i] = {{s.x, s.y, s.z}, s.color, s.u, s.v, zBias, motionId};
		}
		return;
	}

	// The fourth word of a RenderWare row is metadata and can contain any bit pattern.
	const __m128i xyzMask = _mm_set_epi32(0, -1, -1, -1);
	const auto row = [&](const rw::RwV3d &v) {
		return _mm_castsi128_ps(_mm_and_si128(_mm_loadu_si128(reinterpret_cast<const __m128i *>(&v)), xyzMask));
	};
	const __m128 right = row(ltm->right), up = row(ltm->up), at = row(ltm->at), pos = row(ltm->pos);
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
