// Copyright (c) 2026 Softik Inquisitor (https://t.me/softik_inquisitor). SPDX-License-Identifier: CC-BY-NC-SA-4.0 (see LICENSE).
#include "postfx_raster.h"
#include "../core/gta_addrs.h"
#include "../core/log.h"
#include "../core/patch.h"
#include "../core/rw_types.h"

namespace mc::sim {

namespace {

struct Size {
	int32_t w = 0;
	int32_t h = 0;
};

bool ReadRasterSize(const rw::RwRaster *raster, Size &size)
{
	rw::RwRaster snapshot{};
	if (!SafeReadBytes(raster, &snapshot, sizeof(snapshot)))
		return false;
	size = {snapshot.width, snapshot.height};
	return true;
}

bool ReadPostFxSize(Size &size)
{
	const rw::RwRaster *front = nullptr;
	if (!SafeReadBytes(reinterpret_cast<const void *>(gta::kPostFxFrontRaster), &front, sizeof(front)))
		return false;
	return !front || ReadRasterSize(front, size);
}

} // namespace

bool SyncPostFxRaster(uint32_t backW, uint32_t backH)
{
	const rw::RwCameraRasterPrefix *camera = nullptr;
	rw::RwCameraRasterPrefix snapshot{};
	Size cam, front;
	if (!SafeReadBytes(reinterpret_cast<const void *>(gta::kSceneCamera), &camera, sizeof(camera)) ||
	    !SafeReadBytes(camera, &snapshot, sizeof(snapshot)) ||
	    !ReadRasterSize(snapshot.frameBuffer, cam) ||
	    cam.w <= 0 || cam.h <= 0 || static_cast<uint32_t>(cam.w) != backW || static_cast<uint32_t>(cam.h) != backH ||
	    !ReadPostFxSize(front))
		return false;

	const auto action = DecidePostFxRaster(cam.w, cam.h, static_cast<int>(backW), static_cast<int>(backH), front.w, front.h);
	Size rebuilt;
	const auto result = ApplyPostFxRaster(action, cam.w, cam.h, [&] {
		reinterpret_cast<void(__cdecl *)()>(gta::kPostFxSetupBackBuffer)();
		ReadPostFxSize(rebuilt);
		return rebuilt;
	});
	if (result == PostFxRasterResult::kRebuilt)
		LogInfo("PostFx: frame copy resized from %dx%d to %dx%d", front.w, front.h, rebuilt.w, rebuilt.h);
	else if (result == PostFxRasterResult::kFailed)
		LogWarn("PostFx: frame copy %dx%d does not cover the %dx%d camera after rebuild", rebuilt.w, rebuilt.h, cam.w, cam.h);

	// GTA's Update owns allocation retries when SetupBackBufferVertex leaves the raster null.
	return result != PostFxRasterResult::kWait;
}

} // namespace mc::sim
