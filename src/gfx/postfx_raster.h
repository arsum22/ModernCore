// Copyright (c) 2026 Softik Inquisitor (https://t.me/softik_inquisitor). SPDX-License-Identifier: CC-BY-NC-SA-4.0 (see LICENSE).
#pragma once

#include <stdint.h>

namespace mc::gfx {

enum class PostFxRasterAction : uint8_t { kWait = 0, kKeep, kRebuild };

// CPostEffects copies the frame into a power-of-two raster and draws its filters with a quad of the same size.
// CPostEffects::SetupBackBufferVertex sizes both once per video mode change. SilentPatch removes that call from
// SetVideoMode and repeats it only in the GTA menu, so a mode changed by a client keeps the old raster:
// 2048x1024 from a 1280x720 start leaves every row below 1024 unfiltered at 1920x1200.
inline PostFxRasterAction DecidePostFxRaster(int camW, int camH, int backW, int backH, int rasterW, int rasterH)
{
	// GTA updates the camera raster after Reset. Rebuilding earlier would size the copy for the old mode again.
	if (camW <= 0 || camH <= 0 || camW != backW || camH != backH) return PostFxRasterAction::kWait;
	// A missing raster is created by GTA. A larger one still covers the whole frame.
	if (rasterW <= 0 || rasterH <= 0) return PostFxRasterAction::kKeep;
	return (rasterW < camW || rasterH < camH) ? PostFxRasterAction::kRebuild : PostFxRasterAction::kKeep;
}

} // namespace mc::gfx
