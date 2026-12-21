// Copyright (c) 2026 Softik Inquisitor (https://t.me/softik_inquisitor). SPDX-License-Identifier: CC-BY-NC-SA-4.0 (see LICENSE).
#include "gfx/retained_frustum.h"
#include "retained/im3d_vertex_pack.h"

#ifdef NDEBUG
#error This test requires assertions
#endif

#include <cassert>
#include <cmath>
#include <cstring>
#include <limits>

using namespace mc;

static float RandomCoordinate(uint32_t &seed)
{
	seed = seed * 1664525u + 1013904223u;
	return static_cast<float>(seed >> 8) * (1.0f / 8192.0f) - 1024.0f;
}

static bool ContainsScalar(const float planes[6][4], const float sphere[4])
{
	const float limit = -(sphere[3] + 0.5f);
	for (uint32_t i = 0; i < 6u; ++i) {
		const auto &p = planes[i];
		if (p[0] * sphere[0] + p[1] * sphere[1] + p[2] * sphere[2] + p[3] < limit)
			return false;
	}
	return true;
}

static void PackScalar(const rw::RwIm3DVertex *src, gfx::WorldIm3DVertex *dst, uint32_t count,
                       const rw::RwMatrix *ltm, float zBias, uint32_t motionId)
{
	for (uint32_t i = 0; i < count; ++i) {
		const auto &s = src[i];
		const auto n = ltm
			? rw::RwV3d{
				s.x * ltm->right.x + s.y * ltm->up.x + s.z * ltm->at.x + ltm->pos.x,
				s.x * ltm->right.y + s.y * ltm->up.y + s.z * ltm->at.y + ltm->pos.y,
				s.x * ltm->right.z + s.y * ltm->up.z + s.z * ltm->at.z + ltm->pos.z}
			: rw::RwV3d{s.x, s.y, s.z};
		dst[i] = {{n.x, n.y, n.z}, s.color, s.u, s.v, zBias, motionId};
	}
}

int main()
{
	uint32_t seed = 113u;
	const float inf = std::numeric_limits<float>::infinity();
	for (uint32_t p = 0; p < 6u; ++p) {
		float planes[6][4]{};
		planes[p][0] = 1.0f;
		planes[p][3] = -4.0f;
		const gfx::RetainedFrustum frustum(planes);
		const float sphere[4] = {2.5f, 0.0f, 0.0f, 1.0f};
		assert(frustum.Contains(sphere));
		const float outside[4] = {std::nextafter(2.5f, -inf), 0.0f, 0.0f, 1.0f};
		assert(!frustum.Contains(outside));
	}
	for (uint32_t run = 0; run < 64u; ++run) {
		float planes[6][4];
		for (auto &plane : planes)
			for (float &v : plane) v = RandomCoordinate(seed) * (1.0f / 1024.0f);
		const gfx::RetainedFrustum frustum(planes);
		for (uint32_t i = 0; i < 256u; ++i) {
			float s[4] = {RandomCoordinate(seed), RandomCoordinate(seed),
			              RandomCoordinate(seed), std::fabs(RandomCoordinate(seed))};
			if (i == 0u) s[0] = std::numeric_limits<float>::quiet_NaN();
			if (i == 1u) s[3] = inf;
			if (i == 2u) s[3] = -inf;
			if (i == 3u) s[3] = std::numeric_limits<float>::quiet_NaN();
			assert(frustum.Contains(s) == ContainsScalar(planes, s));
		}
	}

	rw::RwIm3DVertex src[17]{};
	gfx::WorldIm3DVertex got[17], expected[17];
	const rw::RwMatrix matrix{{0.25f, -3.0f, 1.0f}, 0x7F800001u, {2.0f, 0.125f, -1.0f}, 3u,
	                          {1.75f, -0.5f, 9.0f}, 0xFFFFFFFFu, {-50.0f, 5.0f, 800.0f}, 1u};
	for (uint32_t i = 0; i < 17u; ++i) {
		src[i].x = RandomCoordinate(seed);
		src[i].y = RandomCoordinate(seed);
		src[i].z = RandomCoordinate(seed);
		src[i].color = 0x7FC00000u | seed;
		src[i].u = RandomCoordinate(seed);
		src[i].v = RandomCoordinate(seed);
	}
	for (const rw::RwMatrix *ltm : {static_cast<const rw::RwMatrix *>(nullptr), &matrix}) {
		for (uint32_t count : {0u, 1u, 3u, 15u}) {
			memset(got, 0xA5, sizeof(got));
			memset(expected, 0xA5, sizeof(expected));
			PackScalar(src + 1u, expected + 1u, count, ltm, -0.0f, 0xFEDCBA98u);
			retained::PackIm3DVertices(src + 1u, got + 1u, count, ltm, -0.0f, 0xFEDCBA98u);
			assert(memcmp(got, expected, sizeof(got)) == 0);
		}
	}

	// Non-finite source coords must never bleed NaN from lane 3 into d.bgra.
	{
		rw::RwIm3DVertex nonFin[3]{};
		nonFin[0] = {inf, 1.0f, -1.0f, 0, 0, 0, 0xA1B2C3D4u, 0.25f, 0.75f};
		nonFin[1] = {0.0f, -inf, 2.0f, 0, 0, 0, 0x12345678u, -1.0f, 3.0f};
		nonFin[2] = {std::numeric_limits<float>::quiet_NaN(), 0.0f, inf, 0, 0, 0, 0xDEADCAFEu, 0.5f, 0.5f};
		gfx::WorldIm3DVertex out[3]{}, ref[3]{};
		PackScalar(nonFin, ref, 3u, &matrix, 0.001f, 42u);
		retained::PackIm3DVertices(nonFin, out, 3u, &matrix, 0.001f, 42u);
		for (uint32_t i = 0; i < 3u; ++i) {
			assert(out[i].bgra == ref[i].bgra);
			assert(out[i].u == ref[i].u && out[i].v == ref[i].v);
			assert(out[i].zBias == ref[i].zBias && out[i].motionId == ref[i].motionId);
		}
	}
}
