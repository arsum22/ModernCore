// Copyright (c) 2026 Softik Inquisitor (https://t.me/softik_inquisitor). SPDX-License-Identifier: CC-BY-NC-SA-4.0 (see LICENSE).
#pragma once

#include <atomic>
#include <stdint.h>

namespace mc::gfx {

enum class FseSyncAction : uint8_t {
	kNone = 0,
	kEnterFse,
	kExitFse,
	kCleanupImplicitExit,
};

// Tracks authoritative WM_ACTIVATEAPP focus transitions alongside Win32 foreground state so
// Anti-AFK plugins hooking GetForegroundWindow() cannot break Alt+Tab or re-hijack FSE (#25).
struct WindowFocusState {
	std::atomic<bool>     appActive{ true };   // [Atomic: Main->Render/Main]
	std::atomic<uint32_t> transitionSeq{ 0u }; // [Atomic: Main->Main]

	uint32_t OnActivateApp(bool active) {
		appActive.store(active, std::memory_order_release);
		return transitionSeq.fetch_add(1u, std::memory_order_acq_rel) + 1u;
	}

	bool IsAppActive() const {
		return appActive.load(std::memory_order_acquire);
	}

	bool IsEffectiveFocused(bool windowVisible, bool isIconic, bool fgMatchesHwnd) const {
		return appActive.load(std::memory_order_acquire) && windowVisible && !isIconic && fgMatchesHwnd;
	}

	bool ShouldExecuteDeferredMinimize(uint32_t postedSeq, bool fgMatchesHwnd) const {
		(void)fgMatchesHwnd;
		if (appActive.load(std::memory_order_acquire))
			return false;
		const uint32_t cur = transitionSeq.load(std::memory_order_acquire);
		return postedSeq == 0u || postedSeq == cur;
	}

	bool ShouldExecuteDeferredRestore(uint32_t postedSeq) const {
		if (!appActive.load(std::memory_order_acquire))
			return false;
		const uint32_t cur = transitionSeq.load(std::memory_order_acquire);
		return postedSeq == 0u || postedSeq == cur;
	}

	static FseSyncAction DecideFseAction(bool wantFse, bool wasFse, bool actualDxgiFse) {
		if (wantFse && !actualDxgiFse) return FseSyncAction::kEnterFse;
		if (!wantFse && actualDxgiFse) return FseSyncAction::kExitFse;
		if (!wantFse && !actualDxgiFse && wasFse) return FseSyncAction::kCleanupImplicitExit;
		return FseSyncAction::kNone;
	}
};

} // namespace mc::gfx
