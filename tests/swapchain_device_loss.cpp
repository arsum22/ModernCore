// Copyright (c) 2026 Softik Inquisitor (https://t.me/softik_inquisitor). SPDX-License-Identifier: CC-BY-NC-SA-4.0 (see LICENSE).
// Regression test: ResizeBuffers failures are classified. A removed/reset device has to latch the loss
// (fall back to native), while a resize that races the in-flight frame or a mode change must stay
// retriable - latching those would disable the D3D11 path on an ordinary window resize.
//
// Field evidence (#162, Intel UHD): "Present device lost (hr=0x887A0005)" -> TdrRecovered ->
// "ResizeBuffers(1920x1200) failed (hr=0x887A0005) -> recovering backbuffer" twice -> crash.
#include "gfx/swapchain_failure.h"

#include <cstdio>
#include <fstream>
#include <string>

namespace {

int g_failures = 0;

void Check(bool cond, const char *what)
{
	if (!cond) { ++g_failures; std::printf("  FAIL: %s\n", what); }
}

} // namespace

int main()
{
	puts("[swapchain_device_loss]");

	// Device gone: Present would report the same HRESULTs, so the resize path must latch it.
	Check(mc::gfx::ShouldLatchSwapChainLoss(mc::gfx::kHrDeviceRemoved), "DEVICE_REMOVED latches the loss");
	Check(mc::gfx::ShouldLatchSwapChainLoss(mc::gfx::kHrDeviceReset), "DEVICE_RESET latches the loss");
	Check(mc::gfx::IsSwapChainDeviceLoss(mc::gfx::kHrDeviceRemoved) && mc::gfx::IsSwapChainDeviceLoss(mc::gfx::kHrDeviceReset),
	      "device-loss HRESULTs are recognised");

	// Races with an in-flight frame or an unfinished mode change: retriable, must not latch.
	Check(!mc::gfx::ShouldLatchSwapChainLoss(mc::gfx::kHrInvalidCall), "INVALID_CALL does not latch");
	Check(mc::gfx::IsTransientSwapFailure(mc::gfx::kHrInvalidCall), "INVALID_CALL is transient");
	Check(mc::gfx::IsTransientSwapFailure(mc::gfx::kHrWasStillDrawing), "WAS_STILL_DRAWING is transient");
	Check(mc::gfx::IsTransientSwapFailure(mc::gfx::kHrAccessLost), "ACCESS_LOST is transient");
	Check(mc::gfx::IsTransientSwapFailure(mc::gfx::kHrNotCurrentlyAvailable), "NOT_CURRENTLY_AVAILABLE is transient");
	Check(mc::gfx::IsTransientSwapFailure(mc::gfx::kHrNonexclusive), "NONEXCLUSIVE is transient");
	Check(!mc::gfx::IsTransientSwapFailure(mc::gfx::kHrDeviceRemoved), "device loss is never 'transient'");

	// Anything else is reported once and retried on the next resize.
	Check(!mc::gfx::ShouldLatchSwapChainLoss(static_cast<int32_t>(0x8007000Eu)), "out of memory does not latch the device");
	Check(mc::gfx::ShouldLatchSwapChainLoss(mc::gfx::kHrDeviceHung), "DEVICE_HUNG latches the loss");
	Check(!mc::gfx::IsTransientSwapFailure(static_cast<int32_t>(0x8007000Eu)), "out of memory is logged, not swallowed");

	// Success and the occluded status never count as a lost device.
	Check(!mc::gfx::ShouldLatchSwapChainLoss(mc::gfx::kHrOk), "S_OK is not a failure");
	Check(!mc::gfx::ShouldLatchSwapChainLoss(mc::gfx::kHrStatusOccluded), "OCCLUDED is a status, not a loss");

	// Structural guard: both ResizeBuffers paths must go through the classifier, and the old
	// "recovering backbuffer" wording (nothing recovered) must not come back.
	{
		std::ifstream f("src/gfx/d3d11_presenter_pace.cpp", std::ios::binary);
		if (f) {
			std::string src((std::istreambuf_iterator<char>(f)), std::istreambuf_iterator<char>());
			size_t calls = 0;
			for (size_t at = src.find("NoteSwapResizeFailure("); at != std::string::npos;
			     at = src.find("NoteSwapResizeFailure(", at + 1u)) ++calls;
			Check(calls >= 2u, "both ResizeBuffers paths classify the failure");
			Check(src.find("recovering backbuffer") == std::string::npos,
			      "the resize path no longer claims to recover in place");
		}
	}

	if (g_failures) { std::printf("[swapchain_device_loss] %d failure(s)\n", g_failures); return 1; }
	puts("[swapchain_device_loss] OK");
	return 0;
}
