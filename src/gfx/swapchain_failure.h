// Copyright (c) 2026 Softik Inquisitor (https://t.me/softik_inquisitor). SPDX-License-Identifier: CC-BY-NC-SA-4.0 (see LICENSE).
#pragma once

#include <stdint.h>

namespace mc::gfx {

// Swap-chain HRESULT classification, kept free of <dxgi.h> so it can be unit-tested off Windows.
// d3d11_presenter_pace.cpp static_asserts every mirror against the real DXGI constant, so the two
// definitions can never drift apart in the shipped build.
inline constexpr int32_t kHrOk                    = 0;
inline constexpr int32_t kHrInvalidCall           = static_cast<int32_t>(0x887A0001u);
inline constexpr int32_t kHrDeviceRemoved         = static_cast<int32_t>(0x887A0005u);
inline constexpr int32_t kHrDeviceHung            = static_cast<int32_t>(0x887A0006u);
inline constexpr int32_t kHrDeviceReset           = static_cast<int32_t>(0x887A0007u);
inline constexpr int32_t kHrWasStillDrawing       = static_cast<int32_t>(0x887A000Au);
inline constexpr int32_t kHrNonexclusive          = static_cast<int32_t>(0x887A0021u);
inline constexpr int32_t kHrNotCurrentlyAvailable = static_cast<int32_t>(0x887A0022u);
inline constexpr int32_t kHrAccessLost            = static_cast<int32_t>(0x887A0026u);
inline constexpr int32_t kHrStatusOccluded        = static_cast<int32_t>(0x087A0001u);

// The device is gone for good: Present reports the same HRESULTs, and nothing can be recreated in place.
inline constexpr bool IsSwapChainDeviceLoss(int32_t hr)
{
	return hr == kHrDeviceRemoved || hr == kHrDeviceReset || hr == kHrDeviceHung;
}

// Resolves itself once the in-flight frame or the pending mode change completes. Latching these would
// disable the D3D11 path on an ordinary windowed resize, which races the render thread by design.
inline constexpr bool IsTransientSwapFailure(int32_t hr)
{
	return hr == kHrInvalidCall || hr == kHrWasStillDrawing || hr == kHrAccessLost ||
	       hr == kHrNotCurrentlyAvailable || hr == kHrNonexclusive || hr == kHrStatusOccluded;
}

inline constexpr bool ShouldLatchSwapChainLoss(int32_t hr)
{
	return hr < 0 && IsSwapChainDeviceLoss(hr);
}

} // namespace mc::gfx
