// Copyright (c) 2026 Softik Inquisitor (https://t.me/softik_inquisitor). SPDX-License-Identifier: CC-BY-NC-SA-4.0 (see LICENSE).
#pragma once

#include <stdint.h>

namespace mc::sim {

// Baked COL lighting byte (tColLighting): low nibble = day, high nibble = night, 0..15 each.
// Some COLs bake only one half (the Ocean Docks rails carry 0x0C: day 12, night 0). A zero half means it was never
// baked, so the CPed ground probe must not copy it into CPhysical::m_fContactSurfaceBrightness.
constexpr bool IsPedColLightingBaked(uint8_t lighting)
{
	return (lighting & 0x0Fu) != 0u && (lighting & 0xF0u) != 0u;
}

// Mirrors how the CPed ground probe (0x5E29A9 smoothed / 0x5E2A13 direct) updates m_fContactSurfaceBrightness (+0x12C):
// lit = day/30 * (1 - dnBalance) + night/30 * dnBalance, then prev * (1 - blend) + lit * blend
// (blend = timeStep * 0.1 on the smoothed path, 1 on the direct path). With the fix, unbaked lighting keeps prev.
inline float NextPedContactBrightness(float prev, uint8_t lighting, float dnBalance, float blend, bool fixOn)
{
	if (fixOn && !IsPedColLightingBaked(lighting)) return prev;
	const float day   = static_cast<float>(lighting & 0x0Fu) * (1.0f / 30.0f);
	const float night = static_cast<float>(lighting >> 4u) * (1.0f / 30.0f);
	const float lit   = day * (1.0f - dnBalance) + night * dnBalance;
	return prev * (1.0f - blend) + lit * blend;
}

} // namespace mc::sim
