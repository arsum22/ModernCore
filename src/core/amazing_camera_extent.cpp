// Copyright (c) 2026 Softik Inquisitor (https://t.me/softik_inquisitor). SPDX-License-Identifier: CC-BY-NC-SA-4.0.
#include "amazing_camera_extent.h"
#include "gta_addrs.h"
#include "log.h"
#include "patch.h"

#include <string.h>

namespace mc {

namespace {

using CreateRasterFn = uintptr_t (__cdecl *)(uint32_t, uint32_t, uint32_t, uint32_t);
constexpr uintptr_t kRsGlobalExtent = gta::kRsGlobalMaximumWidth;
constexpr uintptr_t kCameraLoadRva = gta::kSceneCameraExtentLoadRva;
constexpr uintptr_t kColorCallRva = gta::kSceneColorRasterCallRva;
constexpr uintptr_t kDepthCallRva = gta::kSceneDepthRasterCallRva;
constexpr uintptr_t kRasterCreateRva = gta::kRwRasterCreateRva;
constexpr uint8_t kCameraExtentLoads[] = {
	0x8B, 0x3D, 0x48, 0x70, 0xC1, 0x00, 0x8B, 0x1D, 0x44, 0x70, 0xC1, 0x00,
};
static_assert(sizeof(AmazingStartupExtent) == 2 * sizeof(uint32_t));

struct RasterCall {
	uintptr_t site;
	uint8_t original[5];
	uint8_t installed[5];
};

struct CameraExtentPlan {
	AmazingStartupExtent requested;
	AmazingStartupExtent fitted;
	bool colorApplied;
};

RasterCall g_colorCall{}, g_depthCall{}; // [GameThread] Installed during primary CreateDevice.
CreateRasterFn g_rasterCreate = nullptr; // [GameThread] Shared native target of both verified calls.
CameraExtentPlan g_cameraPlan{}; // [GameThread] Consumed by InitializeScene.

template<bool IsColor>
uintptr_t __cdecl CreateCameraRaster(uint32_t width, uint32_t height, uint32_t depth, uint32_t flags)
{
	auto &plan = g_cameraPlan;
	if (!plan.fitted.width) return g_rasterCreate(width, height, depth, flags);

	const DWORD entryError = GetLastError();
	AmazingStartupExtent extent{width, height};
	if (extent == plan.requested || extent == plan.fitted) {
		if constexpr (IsColor) {
			// InitializeScene already loaded RsGlobal into registers before creating either raster.
			AmazingStartupExtent current{};
			plan.colorApplied = SafeReadBytes(reinterpret_cast<const void *>(kRsGlobalExtent), &current, sizeof(current)) &&
			    (current == plan.fitted || (current == plan.requested &&
			     PatchBytes(kRsGlobalExtent, &current, &plan.fitted, sizeof(current))));
			if (!plan.colorApplied)
				LogWarn("Amazing: camera extent changed before scene setup");
		}
		if (plan.colorApplied) extent = plan.fitted;
	}
	if constexpr (!IsColor) plan = {};
	SetLastError(entryError);
	return g_rasterCreate(extent.width, extent.height, depth, flags);
}

void EncodeCall(uint8_t (&bytes)[5], uintptr_t site, uintptr_t target)
{
	const uint32_t rel = static_cast<uint32_t>(target - (site + sizeof(bytes)));
	bytes[0] = 0xE8;
	memcpy(bytes + 1, &rel, sizeof(rel));
}

RasterCall MakeRasterCall(uintptr_t site, uintptr_t target, CreateRasterFn wrapper)
{
	RasterCall call{site, {}, {}};
	EncodeCall(call.original, site, target);
	EncodeCall(call.installed, site, reinterpret_cast<uintptr_t>(wrapper));
	return call;
}

template<size_t N>
bool MatchesBytes(uintptr_t address, const uint8_t (&expected)[N])
{
	uint8_t current[N]{};
	return SafeReadBytes(reinterpret_cast<const void *>(address), current, N) &&
	       memcmp(current, expected, N) == 0;
}

void RestoreRasterCall(RasterCall &call)
{
	if (!call.site) return;
	if (PatchBytes(call.site, call.installed, call.original, sizeof(call.original)))
		call = {};
}

bool InstallCameraRasterCalls()
{
	uintptr_t begin = 0, end = 0;
	if (!IsGta10US() || !GetModuleImageRange(GetModuleHandleW(nullptr), begin, end) ||
	    end <= begin || end - begin <= kRasterCreateRva ||
	    !MatchesBytes(begin + kCameraLoadRva, kCameraExtentLoads))
		return false;

	if (g_colorCall.site || g_depthCall.site)
		return g_colorCall.site && g_depthCall.site &&
		       MatchesBytes(g_colorCall.site, g_colorCall.installed) &&
		       MatchesBytes(g_depthCall.site, g_depthCall.installed);

	const uintptr_t target = begin + kRasterCreateRva;
	const auto color = MakeRasterCall(begin + kColorCallRva, target, &CreateCameraRaster<true>);
	const auto depth = MakeRasterCall(begin + kDepthCallRva, target, &CreateCameraRaster<false>);
	if (!IsExecutableCodeAddr(target) || !MatchesBytes(color.site, color.original) ||
	    !MatchesBytes(depth.site, depth.original))
		return false;

	g_rasterCreate = reinterpret_cast<CreateRasterFn>(target);
	if (!PatchBytes(color.site, color.original, color.installed, sizeof(color.original))) return false;
	g_colorCall = color;
	if (!PatchBytes(depth.site, depth.original, depth.installed, sizeof(depth.original))) {
		RestoreRasterCall(g_colorCall);
		return false;
	}
	g_depthCall = depth;
	return true;
}

} // namespace

AmazingStartupExtent FitAmazingStartupExtent(AmazingStartupExtent requested, AmazingStartupExtent client)
{
	if (client.width < 64u || client.height < 64u ||
	    (requested.width <= client.width && requested.height <= client.height))
		return {};
	if (!InstallCameraRasterCalls()) {
		LogWarn("Amazing: startup resize skipped because the camera raster calls could not be verified");
		return {};
	}
	// Amazing can retain the original viewport. Growing either axis leaves an undrawn strip
	// that the presenter's full-window blit would otherwise scale along with the scene.
	return {requested.width < client.width ? requested.width : client.width,
	        requested.height < client.height ? requested.height : client.height};
}

void PlanAmazingCameraExtent(AmazingStartupExtent requested, AmazingStartupExtent fitted)
{
	g_cameraPlan = {requested, fitted, false};
	LogInfo("Amazing: startup buffers fitted to the client area (%ux%u -> %ux%u)",
	        requested.width, requested.height, fitted.width, fitted.height);
}

void UninstallAmazingCameraExtent()
{
	g_cameraPlan = {};
	RestoreRasterCall(g_depthCall);
	RestoreRasterCall(g_colorCall);
}

} // namespace mc
