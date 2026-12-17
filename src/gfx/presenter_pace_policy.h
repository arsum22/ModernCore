// Copyright (c) 2026 Softik Inquisitor (https://t.me/softik_inquisitor). SPDX-License-Identifier: CC-BY-NC-SA-4.0 (see LICENSE).
#pragma once

#include <algorithm>
#include <cmath>
#include <stdint.h>

namespace mc::gfx {

struct GpuBoundNoReplayState {
	uint32_t noReplaySimStreak = 0u;
	uint32_t gpuRecoverStreak  = 0u;
	bool     active            = false;

	void Reset() {
		noReplaySimStreak = 0u;
		gpuRecoverStreak  = 0u;
		active            = false;
	}

	bool Update(uint32_t effCfgSimHz, uint32_t cap, float curFps, uint32_t replayExecForSim,
	            float emaSimExecMs, float emaPresMs, float lastGpuMs, bool &outJustEntered) {
		outJustEntered = false;
		if (effCfgSimHz == 0u || (cap > 0u && cap <= effCfgSimHz)) {
			Reset();
			return false;
		}
		const float simBudgetMs = 1000.0f / static_cast<float>(effCfgSimHz);
		const float rtFrameMs   = emaSimExecMs + emaPresMs;
		if (!active) {
			// Only classify as GPU/RT-bound when GPU or RenderThread is actually near/over Sim budget:
			// a CPU-bound SimThread (e.g. 78 Hz Sim with 6.1 ms GPU and 6.0 ms RT, #71973) has ample GPU
			// headroom and MUST keep Replay pinned instead of entering a Replay-starved death spiral.
			const bool gpuOrRtBusy = (lastGpuMs >= simBudgetMs * 0.88f) ||
			                         (rtFrameMs >= simBudgetMs * 0.88f) ||
			                         (lastGpuMs <= 0.0f && rtFrameMs <= 0.0f);
			if (replayExecForSim == 0u && curFps > 1.0f && curFps < static_cast<float>(effCfgSimHz) * 0.94f && gpuOrRtBusy) {
				if (++noReplaySimStreak >= 12u) {
					active           = true;
					gpuRecoverStreak = 0u;
					outJustEntered   = true;
				}
			} else {
				noReplaySimStreak = 0u;
			}
		} else {
			const bool rtHeadroom = (rtFrameMs > 0.0f && rtFrameMs < simBudgetMs * 0.78f);
			const bool gpuFast    = rtHeadroom && (lastGpuMs > 0.0f && lastGpuMs < simBudgetMs * 0.78f);
			const bool fpsUp      = (curFps >= static_cast<float>(effCfgSimHz) * 0.98f) &&
			                        (rtFrameMs <= 0.0f || rtFrameMs < simBudgetMs * 0.88f);
			if (gpuFast || fpsUp) {
				if (++gpuRecoverStreak >= 12u) Reset();
			} else {
				gpuRecoverStreak = 0u;
			}
		}
		return active;
	}
};

struct GpuPaceDepthPolicy {
	// On CEF servers (Amazing/Arizona), keep 2-in-flight up to 7.5/9.5 ms so mid/low-end GPUs (Vega 8, GT 740M,
	// MX130 at 4.5-7.5 ms, #57229/#71973) pipeline smoothly instead of serializing in 1-in-flight lockstep;
	// wsdCool still drops immediately to 1-in-flight on any real Chromium CEF preemption stall.
	static constexpr float CefInit2InFlightMs()  { return 8.00f; }
	static constexpr float CefClimb2InFlightMs() { return 7.50f; }
	static constexpr float CefDrop1InFlightMs()  { return 9.50f; }
	static constexpr float CefMaxLat4Ms()        { return 9.50f; }

	static float CefPreemptPresThresholdMs(float effGpuMs) {
		return (std::max)(4.00f, effGpuMs * 1.15f);
	}

	static uint32_t Step(uint32_t cap, float fps, float effGpu, bool hasCef, bool directBb, bool isVirtualGpu,
	                     uint32_t &paceDepthState, uint32_t &paceHoldFrames, uint32_t &wsdCooldownFrames) {
		uint32_t maxAllowed = 4u;
		if (cap > 0u && cap < 120u) maxAllowed = 1u;
		else if (cap > 0u && cap < 500u) maxAllowed = 2u;
		else if (cap > 0u && cap < 2000u) maxAllowed = 3u;
		if (isVirtualGpu && maxAllowed > 3u) maxAllowed = 3u;
		if (hasCef && maxAllowed > (directBb ? 3u : 2u)) maxAllowed = directBb ? 3u : 2u;

		const bool wsdCool = (wsdCooldownFrames > 0u);
		if (wsdCool) --wsdCooldownFrames;
		if (paceDepthState == 0u) {
			uint32_t init = 1u;
			if (effGpu < 0.65f && (fps <= 0.0f || fps >= 1800.0f)) init = 4u;
			else if (effGpu < 1.50f && (fps <= 0.0f || fps >= 500.0f)) init = 3u;
			else if (effGpu < 12.0f) init = 2u;
			if (hasCef) {
				const uint32_t cefCap = wsdCool ? 1u
				    : ((effGpu > 0.0f && effGpu < 0.70f) ? 3u
				    : ((effGpu > 0.0f && effGpu < CefInit2InFlightMs()) ? 2u : 1u));
				if (init > cefCap) init = cefCap;
			}
			paceDepthState = (init > maxAllowed) ? maxAllowed : init;
			paceHoldFrames = 0u;
			return paceDepthState;
		}
		const uint32_t cur = paceDepthState;
		if (cur > maxAllowed) {
			paceDepthState = maxAllowed;
			paceHoldFrames = 0u;
			return paceDepthState;
		}
		uint32_t want = cur;
		if (cur == 1u) {
			if (!wsdCool && maxAllowed >= 2u &&
			    (hasCef ? (effGpu > 0.0f && effGpu < CefClimb2InFlightMs()) : (effGpu < 10.0f)))
				want = 2u;
		} else if (cur == 2u) {
			if (wsdCool || (hasCef ? (effGpu <= 0.0f || effGpu > CefDrop1InFlightMs()) : (effGpu > 14.0f)))
				want = 1u;
			else if (maxAllowed >= 3u &&
			         (hasCef ? (effGpu > 0.0f && effGpu < 0.65f)
			                 : (effGpu < 1.35f && (fps <= 0.0f || fps >= 540.0f))))
				want = 3u;
		} else if (cur == 3u) {
			if (wsdCool || (hasCef ? (effGpu <= 0.0f || effGpu > 0.80f)
			                       : (effGpu > 1.70f || (fps > 0.0f && fps < 450.0f))))
				want = 2u;
			else if (!hasCef && maxAllowed >= 4u && effGpu < 0.58f && (fps <= 0.0f || fps >= 1900.0f))
				want = 4u;
		} else if (wsdCool || effGpu > 0.75f || (fps > 0.0f && fps < 1650.0f)) {
			want = 3u;
		}
		if (want != cur) {
			if (++paceHoldFrames >= 16u) {
				paceDepthState = want;
				paceHoldFrames = 0u;
			}
		} else {
			paceHoldFrames = 0u;
		}
		return paceDepthState;
	}
};

enum class VsyncRecoverAction : uint8_t {
	kNone              = 0u,
	kRefreshSwapChain  = 1u,
	kRecreateSwapChain = 2u,
	kExhausted         = 3u,
};

struct VsyncLockSample {
	uint64_t nowMs          = 0ull;
	uint32_t monHz          = 60u;
	uint32_t capFps         = 0u;
	uint32_t effCfgSimHz    = 0u;
	float    renderFps      = 0.0f;
	float    emaPresMs      = 0.0f;
	float    emaPaceWaitMs  = 0.0f;
	float    lastGpuMs      = 0.0f;
	bool     focused        = false;
	bool     allowTearing   = false;
	bool     swapHasTearing = false;
	bool     isUserWindowed = false;
	bool     isVirtualGpu   = false;
	bool     cameraInterp   = false;
};

struct VsyncLockRecoveryState {
	static constexpr uint32_t kStage1Windows      = 6u;     // 3.0s sustained at monHz -> ResizeBuffers / FSE refresh
	static constexpr uint32_t kStage2Windows      = 8u;     // 4.0s still locked -> RecreateSwapChain
	static constexpr uint32_t kUnlockedResetWin   = 4u;     // 2.0s cleanly above monHz -> clear recovery stage
	static constexpr uint64_t kEpisodeCooldownMs  = 15000ull;
	static constexpr uint64_t kStageRetryGapMs    = 4000ull;

	uint32_t lockedWindows   = 0u;
	uint32_t unlockedWindows = 0u;
	uint8_t  stage           = 0u;
	bool     exhausted       = false;
	uint64_t lastActionMs    = 0ull;

	void ResetOnFocusOrReset() {
		lockedWindows   = 0u;
		unlockedWindows = 0u;
		stage           = 0u;
		exhausted       = false;
	}

	VsyncRecoverAction Evaluate(const VsyncLockSample &s) {
		if (!s.focused || !s.allowTearing || !s.swapHasTearing || s.isUserWindowed || s.isVirtualGpu ||
		    s.monHz < 30u || s.monHz > 240u) {
			lockedWindows = 0u;
			return VsyncRecoverAction::kNone;
		}
		if (s.capFps > 0u && s.capFps <= s.monHz + 5u) {
			lockedWindows = 0u;
			return VsyncRecoverAction::kNone;
		}
		if (s.effCfgSimHz > 0u && !s.cameraInterp && s.effCfgSimHz <= s.monHz + 5u) {
			lockedWindows = 0u;
			return VsyncRecoverAction::kNone;
		}

		const float monHzF = static_cast<float>(s.monHz);
		if (s.renderFps >= monHzF * 1.10f) {
			lockedWindows = 0u;
			if (++unlockedWindows >= kUnlockedResetWin &&
			    (lastActionMs == 0ull || (s.nowMs >= lastActionMs && s.nowMs - lastActionMs >= kEpisodeCooldownMs))) {
				stage     = 0u;
				exhausted = false;
			}
			return VsyncRecoverAction::kNone;
		}
		unlockedWindows = 0u;

		const float periodMs    = 1000.0f / monHzF;
		const float hzTol       = (std::max)(1.5f, monHzF * 0.025f);
		const bool  fpsAtHz     = (fabsf(s.renderFps - monHzF) <= hzTol);
		const bool  gpuNotBound = (s.lastGpuMs <= 0.0f || s.lastGpuMs < periodMs * 0.85f);
		const bool  waitBlocked = (s.emaPresMs + s.emaPaceWaitMs) >= (std::max)(4.5f, periodMs * 0.30f);

		if (!fpsAtHz || !gpuNotBound || !waitBlocked) {
			lockedWindows = 0u;
			return VsyncRecoverAction::kNone;
		}
		if (exhausted)
			return VsyncRecoverAction::kNone;

		++lockedWindows;
		if (stage == 0u) {
			if (lockedWindows >= kStage1Windows &&
			    (lastActionMs == 0ull || (s.nowMs >= lastActionMs && s.nowMs - lastActionMs >= kEpisodeCooldownMs))) {
				stage         = 1u;
				lockedWindows = 0u;
				lastActionMs  = s.nowMs;
				return VsyncRecoverAction::kRefreshSwapChain;
			}
		} else if (stage == 1u) {
			if (lockedWindows >= kStage2Windows &&
			    (s.nowMs >= lastActionMs && s.nowMs - lastActionMs >= kStageRetryGapMs)) {
				stage         = 2u;
				lockedWindows = 0u;
				lastActionMs  = s.nowMs;
				return VsyncRecoverAction::kRecreateSwapChain;
			}
		} else {
			if (lockedWindows >= kStage2Windows &&
			    (s.nowMs >= lastActionMs && s.nowMs - lastActionMs >= kStageRetryGapMs)) {
				exhausted     = true;
				lockedWindows = 0u;
				lastActionMs  = s.nowMs;
				return VsyncRecoverAction::kExhausted;
			}
		}
		return VsyncRecoverAction::kNone;
	}
};

} // namespace mc::gfx
