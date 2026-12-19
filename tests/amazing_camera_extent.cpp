// Copyright (c) 2026 Softik Inquisitor (https://t.me/softik_inquisitor). SPDX-License-Identifier: CC-BY-NC-SA-4.0.
#include <cstdio>
#include <cstring>
#include <vector>

#include "core/amazing_camera_extent.cpp"

namespace {

using mc::AmazingStartupExtent;
using RasterCreate = uintptr_t (__cdecl *)(uint32_t, uint32_t, uint32_t, uint32_t);
constexpr AmazingStartupExtent kRequested{1920u, 1080u};
constexpr AmazingStartupExtent kClient{1536u, 864u};
std::vector<uint8_t> g_image(0x400000u);
AmazingStartupExtent g_gameExtent{};
AmazingStartupExtent g_client = kClient;
AmazingStartupExtent g_seen{};
uint32_t g_depth, g_flags;
uintptr_t g_rejectWrite;
unsigned g_fails;

void Check(bool pass, const char *message)
{
	if (pass) return;
	++g_fails;
	std::printf("[FAIL] %s\n", message);
}

uintptr_t ImageBase() { return reinterpret_cast<uintptr_t>(g_image.data()); }

uintptr_t __cdecl NativeRaster(uint32_t w, uint32_t h, uint32_t depth, uint32_t flags)
{
	g_seen = {w, h};
	g_depth = depth;
	g_flags = flags;
	SetLastError(12345u);
	return flags == 2u && (w > g_client.width || h > g_client.height) ? 0u : 0x1234u;
}

RasterCreate ReadRasterCall(uintptr_t rva)
{
	uint32_t rel;
	memcpy(&rel, g_image.data() + rva + 1u, sizeof(rel));
	const uintptr_t target = ImageBase() + rva + 5u + rel;
	return target == ImageBase() + mc::kRasterCreateRva ? &NativeRaster :
	       reinterpret_cast<RasterCreate>(target);
}

void WriteNativeCall(uintptr_t rva)
{
	const uint32_t rel = static_cast<uint32_t>(mc::kRasterCreateRva - (rva + 5u));
	g_image[rva] = 0xE8;
	memcpy(g_image.data() + rva + 1u, &rel, sizeof(rel));
}

} // namespace

namespace mc {

bool IsGta10US() { return true; }
bool GetModuleImageRange(HMODULE, uintptr_t &begin, uintptr_t &end)
{
	begin = ImageBase();
	end = begin + g_image.size();
	return true;
}
bool IsExecutableCodeAddr(uintptr_t addr) { return addr == ImageBase() + kRasterCreateRva; }
bool SafeReadBytes(const void *src, void *dst, size_t size)
{
	if (reinterpret_cast<uintptr_t>(src) == kRsGlobalExtent) src = &g_gameExtent;
	memcpy(dst, src, size);
	return true;
}
bool PatchBytes(uintptr_t addr, const void *expected, const void *replacement, size_t size)
{
	if (addr == g_rejectWrite) return false;
	const bool gameExtent = addr == kRsGlobalExtent;
	void *dst = gameExtent ? static_cast<void *>(&g_gameExtent) : reinterpret_cast<void *>(addr);
	if (memcmp(dst, expected, size) != 0) return false;
	memcpy(dst, replacement, size);
	return true;
}
void LogInfo(const char *, ...) {}
void LogWarn(const char *, ...) {}

} // namespace mc

int main()
{
	using namespace mc;
	WriteNativeCall(kColorCallRva);
	WriteNativeCall(kDepthCallRva);
	memcpy(g_image.data() + kCameraLoadRva, kCameraExtentLoads, sizeof(kCameraExtentLoads));
	Check(NativeRaster(kRequested.width, kRequested.height, 0u, 2u) == 0u,
	      "Expected baseline RenderWare refusal of 1920x1080 color raster for 1536x864 HWND");
	Check(FitAmazingStartupExtent(kClient, kClient) == AmazingStartupExtent{} &&
	      FitAmazingStartupExtent({1280u, 720u}, kClient) == AmazingStartupExtent{} &&
	      FitAmazingStartupExtent(kRequested, {0u, 0u}) == AmazingStartupExtent{}, "Fitted empty or compatible extent");

	g_image[kDepthCallRva] = 0x90;
	Check(FitAmazingStartupExtent(kRequested, kClient) == AmazingStartupExtent{} &&
	      ReadRasterCall(kColorCallRva) == &NativeRaster, "Accepted a single valid camera call site");
	WriteNativeCall(kDepthCallRva);
	g_image[kCameraLoadRva] = 0x90;
	Check(FitAmazingStartupExtent(kRequested, kClient) == AmazingStartupExtent{} &&
	      ReadRasterCall(kColorCallRva) == &NativeRaster, "Accepted an unverified RsGlobal load");
	g_image[kCameraLoadRva] = kCameraExtentLoads[0];
	g_rejectWrite = ImageBase() + kDepthCallRva;
	Check(FitAmazingStartupExtent(kRequested, kClient) == AmazingStartupExtent{} &&
	      ReadRasterCall(kColorCallRva) == &NativeRaster, "Left color patched after depth patch failed");
	g_rejectWrite = 0;

	const auto fitted = FitAmazingStartupExtent(kRequested, kClient);
	Check(fitted == kClient, "D3D11 targets did not select the actual 1536x864 client extent");
	g_rasterCreate = &NativeRaster;
	g_gameExtent = kRequested;
	PlanAmazingCameraExtent(kRequested, fitted);
	const auto color = ReadRasterCall(kColorCallRva);
	const auto depth = ReadRasterCall(kDepthCallRva);
	Check(color(kRequested.width, kRequested.height, 32u, 2u) == 0x1234u &&
	      g_seen == kClient && g_depth == 32u && g_flags == 2u && GetLastError() == 12345u,
	      "RenderWare color still fails or disagrees with D3D11 targets");
	Check(depth(kRequested.width, kRequested.height, 24u, 1u) == 0x1234u &&
	      g_seen == kClient && g_depth == 24u && g_flags == 1u && GetLastError() == 12345u &&
	      g_gameExtent == kClient, "Depth or RsGlobal differs from the color and drawable extent");
	depth(1280u, 720u, 24u, 1u);
	Check(g_seen == AmazingStartupExtent{1280u, 720u}, "Startup plan changed a later raster creation");

	PlanAmazingCameraExtent(kRequested, fitted);
	g_gameExtent = {1280u, 720u};
	color(kRequested.width, kRequested.height, 32u, 2u);
	depth(kRequested.width, kRequested.height, 24u, 1u);
	Check(g_seen == kRequested && g_gameExtent == AmazingStartupExtent{1280u, 720u},
	      "Overwrote an unexpected RsGlobal extent");

	auto checkMixedMode = [&](AmazingStartupExtent mode, AmazingStartupExtent window, AmazingStartupExtent expected) {
		g_client = window;
		g_gameExtent = mode;
		const auto target = FitAmazingStartupExtent(mode, window);
		std::printf("mode=%ux%u window=%ux%u target=%ux%u\n", mode.width, mode.height,
		            window.width, window.height, target.width, target.height);
		Check(target == expected, "Target extends outside the original viewport or loses drawable pixels");
		PlanAmazingCameraExtent(mode, target);
		Check(color(mode.width, mode.height, 32u, 2u) == 0x1234u && g_seen == expected &&
		      g_gameExtent == expected, "Color raster or RsGlobal exceeds the drawable intersection");
		Check(depth(mode.width, mode.height, 24u, 1u) == 0x1234u && g_seen == expected,
		      "Depth raster differs from the drawable intersection");
	};
	checkMixedMode({1152u, 864u}, {1366u, 768u}, {1152u, 768u});
	checkMixedMode({1920u, 720u}, {1366u, 768u}, {1366u, 720u});
	UninstallAmazingCameraExtent();
	Check(ReadRasterCall(kColorCallRva) == &NativeRaster && ReadRasterCall(kDepthCallRva) == &NativeRaster,
	      "Uninstall did not restore both native calls");
	if (g_fails) return 1;
	puts("Amazing fullscreen startup: 1536x864 targets and camera rasters, native call contract preserved");
	return 0;
}
