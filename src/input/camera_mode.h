// Copyright (c) 2026 Softik Inquisitor (https://t.me/softik_inquisitor). SPDX-License-Identifier: CC-BY-NC-SA-4.0 (see LICENSE).
#pragma once

#include <stdint.h>

namespace mc::input {

// GTA SA 1.0 US CCamera and CCam layout shared by the simulation and camera probe.
inline constexpr uintptr_t kOffActiveCam = 0x059u, kOffCamsArray = 0x174u, kCamStride = 0x238u, kCamOffMode = 0x00Cu;

inline bool IsWhitelistedMode(int16_t mode)
{
	switch (mode) {
	case 4: case 3: case 18: case 22: case 53: case 55: case 65:
	case 7: case 34: case 45: case 46: case 8: case 51: case 16:
		return true;
	default: return false;
	}
}

// Sector scanning precedes the camera publish. A previous-frame mode would drop
// the guard on the first playable frame after a scripted camera.
inline bool ActiveCameraSupportsReplay(const uint8_t *camera)
{
	const uint8_t active = camera[kOffActiveCam];
	if (active >= 3u) return false;
	const auto *cam = camera + kOffCamsArray + active * kCamStride;
	return IsWhitelistedMode(*reinterpret_cast<const int16_t *>(cam + kCamOffMode));
}

} // namespace mc::input
