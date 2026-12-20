// Copyright (c) 2026 Softik Inquisitor (https://t.me/softik_inquisitor). SPDX-License-Identifier: CC-BY-NC-SA-4.0 (see LICENSE).
#pragma once

#include <atomic>
#include <stdint.h>

namespace mc::gfx {

// Why a D3D9 CreateDevice() call was handed to the real d3d9.dll instead of our proxy. The call site
// used to short-circuit straight into `m_real->CreateDevice(...)` with no line in the log, so a log
// that only says "native D3D9 fallback" cannot tell a probe window from a real interop conflict.
enum class CreateDevicePassthrough : uint8_t {
	kNone           = 0u,
	kNotGameWindow  = 1u, // SAMPFUNCS/MoonLoader/ModernFpsBoost/kiero probing with a hidden/tiny window
	kPassiveSafe    = 2u, // L1 passive-safe degrade level: we stay out of the way on purpose
	kSlotBusy       = 3u, // another CreateDevice is in flight: a second device, both would fight over Present
};

// Evaluated in this order, and `slotBusyTaken` is the result of the atomic exchange the caller already
// performed, so the classifier never decides anything the call site did not.
inline CreateDevicePassthrough ClassifyCreateDevicePassthrough(bool gameWindow, bool passiveSafe, bool slotBusyTaken)
{
	if (!gameWindow) return CreateDevicePassthrough::kNotGameWindow;
	if (passiveSafe) return CreateDevicePassthrough::kPassiveSafe;
	if (slotBusyTaken) return CreateDevicePassthrough::kSlotBusy;
	return CreateDevicePassthrough::kNone;
}

inline const char *CreateDevicePassthroughReason(CreateDevicePassthrough why)
{
	switch (why) {
	case CreateDevicePassthrough::kNotGameWindow: return "not the game window";
	case CreateDevicePassthrough::kPassiveSafe:   return "passive-safe degrade level";
	case CreateDevicePassthrough::kSlotBusy:      return "another CreateDevice is in flight";
	case CreateDevicePassthrough::kNone:          break;
	}
	return "no passthrough";
}

// The bring-up stops at the first stage that fails; without the stage name the log only shows the
// generic "D3D11 init failed -> native D3D9 fallback" and the cause is lost.
enum class BringupStage : uint8_t {
	kNone      = 0u,
	kFactory   = 1u, // CreateDXGIFactory1
	kDevice    = 2u, // D3D11CreateDevice
	kExecutor  = 3u, // shaders, constant buffers, adapter detection
	kSwapChain = 4u, // CreateSwapChain + backbuffer views
	kEvents    = 5u, // present-thread synchronisation objects
	kMainTarget   = 6u, // main colour/depth targets after the presenter is up
	kComplete     = 7u,
};

inline const char *BringupStageName(BringupStage stage)
{
	switch (stage) {
	case BringupStage::kFactory:   return "DXGI factory";
	case BringupStage::kDevice:    return "D3D11 device";
	case BringupStage::kExecutor:  return "render executor";
	case BringupStage::kSwapChain: return "swap chain";
	case BringupStage::kEvents:    return "present-thread events";
	case BringupStage::kMainTarget: return "main render targets";
	case BringupStage::kComplete:   return "complete";
	case BringupStage::kNone:      break;
	}
	return "not started";
}

// One line per distinct passthrough reason per process: a probe-device loop must not flood the log,
// but a second, different reason must still be visible.
struct CreateDevicePassthroughLog {
	std::atomic<uint32_t> seen{0u};

	bool ShouldLog(CreateDevicePassthrough why)
	{
		if (why == CreateDevicePassthrough::kNone) return false;
		const uint32_t bit = 1u << static_cast<uint32_t>(why);
		return (seen.fetch_or(bit, std::memory_order_relaxed) & bit) == 0u;
	}
};

} // namespace mc::gfx
