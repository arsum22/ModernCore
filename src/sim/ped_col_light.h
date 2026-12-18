// Copyright (c) 2026 Softik Inquisitor (https://t.me/softik_inquisitor). SPDX-License-Identifier: CC-BY-NC-SA-4.0 (see LICENSE).
#pragma once

#include <stdint.h>

namespace mc::sim {

enum : uint8_t { kRailTrack = 178u };

// A zero component is valid on many surfaces. A rail can inherit just its absent night channel
// from the last lit contact. Preserve the authored day channel and both native blend paths.
inline uint8_t RepairRailLighting(uint8_t material, uint8_t lighting, float previous)
{
	if (material != kRailTrack || lighting == 0u || lighting >= 16u || !(previous > 0.0f && previous <= 0.5f))
		return lighting;
	const auto night = static_cast<uint32_t>(previous * 30.0f + 0.5f);
	return static_cast<uint8_t>(lighting | (night << 4u));
}

} // namespace mc::sim
