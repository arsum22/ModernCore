// Copyright (c) 2026 Softik Inquisitor (https://t.me/softik_inquisitor). SPDX-License-Identifier: CC-BY-NC-SA-4.0 (see LICENSE).
#pragma once

#include "swapchain_failure.h"

#include <dxgi.h>
#include <stdint.h>

namespace mc::gfx {

struct ResetDisplayState {
	bool displayChanged;
	bool exclusiveActive;
	bool exclusiveRequested;
	bool windowModeChanged;

	bool ForceResize(uint64_t frameId, bool displayChangedAfterReset) const
	{
		// Only the initial, unchanged flip chain has no submitted frames or mode transition to flush.
		return frameId != 1u || displayChanged || displayChangedAfterReset || exclusiveActive ||
		       exclusiveRequested || windowModeChanged;
	}
};

inline bool NeedsSwapResize(bool force, UINT w, UINT h, UINT swapW, UINT swapH)
{
	return force || w != swapW || h != swapH;
}

struct FseEntryResult {
	HRESULT mode;
	HRESULT resize;

	bool Active() const { return mode == S_OK && resize == S_OK; }
	bool NeedsRecreate() const
	{
		return (mode == S_OK && resize != S_OK) ||
		       mode == DXGI_ERROR_DEVICE_REMOVED || mode == DXGI_ERROR_DEVICE_RESET;
	}
};

inline FseEntryResult EnterExclusive(auto &swapChain, IDXGIOutput *output, UINT count, UINT width, UINT height, UINT flags)
{
	// MODE_CHANGE_IN_PROGRESS passes SUCCEEDED but the transition is incomplete.
	// Flip-model Present also requires a successful resize after entry (#33).
	const HRESULT mode = swapChain.SetFullscreenState(TRUE, output);
	if (mode != S_OK) return {mode, S_FALSE};
	return {mode, swapChain.ResizeBuffers(count, width, height, DXGI_FORMAT_B8G8R8A8_UNORM, flags)};
}

} // namespace mc::gfx
