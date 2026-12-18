// Copyright (c) 2026 Softik Inquisitor (https://t.me/softik_inquisitor). SPDX-License-Identifier: CC-BY-NC-SA-4.0 (see LICENSE).
// Regression test for Issue #25: Alt+Tab completely fails on Arizona RP when a third-party Anti-AFK plugin
// (e.g. #AntiAFK_2.1_byAIR.asi, reports #58376/#58545/#58578/#61546/#64385/#72192) hooks GetForegroundWindow()
// to spoof focus:
//   (1) kMsgDeferMinimize skips FSE exit + ShowWindow(SW_MINIMIZE) because GetForegroundWindow() == hwnd.
//   (2) SyncExclusiveFullscreenMain sees focused==true after Windows/DWM ejects FSE on Alt+Tab and
//       immediately re-calls SetFullscreenState(TRUE), hijacking the screen back over Discord.
//   (3) RenderThread keeps Focus=1 and blasts background tearing Presents after WM_ACTIVATEAPP(FALSE).
//   (4) Implicit DXGI FSE exit (wasFse=true, actualDxgiFse=false, want=false) skips buffer resize & NOTOPMOST.
//   (5) Preserves normal Alt+Tab, cancelled Alt+Tab, Radmir unfocused boot, and rapid focus bounce invariants.
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <cstdarg>
#include <cstdint>
#include <cstdio>

#include "gfx/window_focus_policy.h"

namespace {

int g_fails = 0;

void Check(bool cond, const char *fmt, ...)
{
	if (!cond) {
		++g_fails;
		va_list ap;
		va_start(ap, fmt);
		fprintf(stderr, "[FAIL] ");
		vfprintf(stderr, fmt, ap);
		fprintf(stderr, "\n");
		va_end(ap);
	}
}

void TestAntiAfkSpoofedForegroundAltTabOutFse()
{
	using mc::gfx::FseSyncAction;
	using mc::gfx::WindowFocusState;

	WindowFocusState fs{};

	// Game starts active in ExclusiveFullscreen=1.
	Check(fs.IsEffectiveFocused(true, false, true),
	      "Initial focused state must be active");

	// User presses Alt+Tab to Discord: OS delivers WM_ACTIVATEAPP(FALSE), while #AntiAFK_2.1_byAIR.asi
	// spoofs GetForegroundWindow() == gameHwnd (fgMatchesHwnd=true).
	const uint32_t deactSeq = fs.OnActivateApp(false);

	// 1. RenderThread / MainThread effective focus MUST drop to false immediately despite spoofed foreground.
	Check(!fs.IsEffectiveFocused(true, false, /*fgMatchesHwnd=*/true),
	      "Issue #25: effective focus must become false after WM_ACTIVATEAPP(FALSE) even when GetForegroundWindow() is spoofed");

	// 2. kMsgDeferMinimize MUST execute even though spoofed GetForegroundWindow() still returns hwnd.
	Check(fs.ShouldExecuteDeferredMinimize(deactSeq, /*windowVisible=*/true),
	      "Issue #25: kMsgDeferMinimize must run after WM_ACTIVATEAPP(FALSE) even when GetForegroundWindow() is spoofed");

	// 3. Windows/DWM implicitly ejects DXGI out of FSE (wasFse=true, actualDxgiFse=false).
	// SyncExclusiveFullscreenMain computes wantFse = focused && fseEnabled -> MUST be false,
	// MUST NOT re-enter FSE, and MUST perform post-exit cleanup (ResizeBuffers + drop WS_EX_TOPMOST).
	const bool focused = fs.IsEffectiveFocused(true, false, /*fgMatchesHwnd=*/true);
	const bool wantFse = focused;
	const FseSyncAction act = WindowFocusState::DecideFseAction(wantFse, /*wasFse=*/true, /*actualDxgiFse=*/false);
	Check(act == FseSyncAction::kCleanupImplicitExit,
	      "Issue #25: implicit DXGI FSE exit while deactivated must run cleanup (got=%u, expected=%u)",
	      static_cast<unsigned>(act), static_cast<unsigned>(FseSyncAction::kCleanupImplicitExit));

	// 4. Subsequent PresentInternal sync while user stays in Discord MUST stay idle (never re-enter FSE!).
	const FseSyncAction idleAct = WindowFocusState::DecideFseAction(wantFse, /*wasFse=*/false, /*actualDxgiFse=*/false);
	Check(idleAct == FseSyncAction::kNone,
	      "Issue #25: must not re-enter FSE while user stays in Discord (got=%u)", static_cast<unsigned>(idleAct));

	// 5. User clicks game on taskbar / Alt+Tabs back in: WM_ACTIVATEAPP(TRUE) restores focus & FSE cleanly.
	const uint32_t actSeq = fs.OnActivateApp(true);
	Check(fs.ShouldExecuteDeferredRestore(actSeq),
	      "Deferred restore must execute for matching WM_ACTIVATEAPP(TRUE) sequence");
	Check(fs.IsEffectiveFocused(true, false, true),
	      "Effective focus must return to true on WM_ACTIVATEAPP(TRUE)");
	const FseSyncAction reenterAct = WindowFocusState::DecideFseAction(true, /*wasFse=*/false, /*actualDxgiFse=*/false);
	Check(reenterAct == FseSyncAction::kEnterFse,
	      "Returning to game must re-enter FSE cleanly");
}

void TestCancelledAltTabAndRapidBounceInvariants()
{
	using mc::gfx::WindowFocusState;

	WindowFocusState fs{};

	// Transient deactivation immediately followed by WM_ACTIVATEAPP(TRUE) before kMsgDeferMinimize is dequeued:
	// stale kMsgDeferMinimize MUST be cancelled so we never minimize an already-refocused game.
	const uint32_t deactSeq = fs.OnActivateApp(false);
	const uint32_t actSeq   = fs.OnActivateApp(true);
	Check(!fs.ShouldExecuteDeferredMinimize(deactSeq, true),
	      "Cancelled Alt+Tab (WM_ACTIVATEAPP(TRUE) arrived before kMsgDeferMinimize) must skip minimize");
	Check(fs.ShouldExecuteDeferredRestore(actSeq),
	      "Latest WM_ACTIVATEAPP(TRUE) must allow deferred restore");

	// Rapid bounce: Activate(actSeq) followed by Deactivate(deactSeq2) before kMsgDeferRestore is dequeued:
	// stale kMsgDeferRestore MUST be ignored so we never restore/re-enter FSE after a newer Alt+Tab out!
	const uint32_t deactSeq2 = fs.OnActivateApp(false);
	Check(!fs.ShouldExecuteDeferredRestore(actSeq),
	      "Stale kMsgDeferRestore after a newer WM_ACTIVATEAPP(FALSE) must be cancelled");
	Check(!fs.ShouldExecuteDeferredMinimize(deactSeq, false),
	      "Stale kMsgDeferMinimize from an earlier cycle must be skipped");
	Check(!fs.ShouldExecuteDeferredMinimize(deactSeq, true),
	      "A visible window must still reject a stale minimize");
	Check(fs.ShouldExecuteDeferredMinimize(deactSeq2, true),
	      "Latest kMsgDeferMinimize must execute cleanly");
}

void TestHiddenLauncherWindow()
{
	mc::gfx::WindowFocusState fs{};
	const auto lost = fs.OnActivateApp(false);
	Check(fs.IsCurrentDeactivation(lost), "Hidden window must still allow fullscreen mode release");
	Check(!fs.ShouldExecuteDeferredMinimize(lost, /*windowVisible=*/false),
	      "Amazing: a hidden launcher window must not be shown as minimized");
	Check(!fs.ShouldExecuteDeferredMinimize(0u, /*windowVisible=*/false),
	      "Amazing: unsequenced minimize must also respect hidden windows");
	Check(fs.ShouldExecuteDeferredMinimize(lost, /*windowVisible=*/true),
	      "Normal Alt+Tab must still minimize the visible game");
	const auto restored = fs.OnActivateApp(true);
	Check(!fs.IsCurrentDeactivation(lost), "Refocus must cancel stale fullscreen mode release");
	Check(fs.ShouldExecuteDeferredRestore(restored) && !fs.ShouldExecuteDeferredMinimize(lost, true),
	      "Hidden boot must preserve the real focus sequence");
}

void TestRadmirUnfocusedBootAndNormalFseExitInvariants()
{
	using mc::gfx::FseSyncAction;
	using mc::gfx::WindowFocusState;

	WindowFocusState fs{};

	// Radmir unfocused boot (no WM_ACTIVATEAPP(FALSE) received yet, but real GetForegroundWindow() != hwnd):
	// IsEffectiveFocused MUST remain false!
	Check(!fs.IsEffectiveFocused(true, false, /*fgMatchesHwnd=*/false),
	      "Unfocused boot (Radmir) must report focused=false when GetForegroundWindow() != hwnd");

	// Iconic / hidden window MUST never report focused even if appActive==true and fgMatchesHwnd==true.
	Check(!fs.IsEffectiveFocused(true, /*isIconic=*/true, true),
	      "Iconic window must never report focused=true");
	Check(!fs.IsEffectiveFocused(/*windowVisible=*/false, false, true),
	      "Hidden window must never report focused=true");

	// Normal explicit FSE exit (wasFse=true, actualDxgiFse=true, want=false) MUST issue kExitFse.
	Check(WindowFocusState::DecideFseAction(false, true, true) == FseSyncAction::kExitFse,
	      "Active FSE with want=false must request kExitFse");
}

void TestIconicWindowReleasesDisplayMode()
{
	using mc::gfx::ShouldPostFullscreenDeactivation;

	// The taskbar button / Win+D minimize the window before WM_ACTIVATEAPP(FALSE). A switched display mode
	// (1280x720 on a 1920x1200 panel) must still be released, or the desktop stays at the game resolution.
	Check(ShouldPostFullscreenDeactivation(true, true, /*iconic=*/true, false, /*needsDisplayRelease=*/true),
	      "Already minimized window must still release a switched display mode");
	Check(!ShouldPostFullscreenDeactivation(true, true, true, false, false),
	      "Minimized window without a switched mode has nothing to do");

	// Alt+Tab and launcher-hidden windows keep their existing behavior.
	Check(ShouldPostFullscreenDeactivation(true, true, false, false, false), "Alt+Tab must minimize fullscreen");
	Check(ShouldPostFullscreenDeactivation(true, false, false, false, true), "Hidden window must release the mode");
	Check(!ShouldPostFullscreenDeactivation(true, false, false, false, false), "Hidden window must stay hidden");
	Check(!ShouldPostFullscreenDeactivation(true, true, false, true, true), "Captioned window must be left alone");
	Check(!ShouldPostFullscreenDeactivation(false, true, true, false, true), "Windowed mode must be left alone");
}

void TestMinimizeBeforeModeRelease()
{
	using mc::gfx::ShouldMinimizeBeforeDisplayRelease;

	// The Win key at 1280x720 on a 1920x1200 panel: mode release first left the game window on the desktop.
	Check(ShouldMinimizeBeforeDisplayRelease(/*needsDisplayRelease=*/true, /*exclusiveFullscreen=*/false),
	      "Switched mode must be released after the window is minimized");
	Check(!ShouldMinimizeBeforeDisplayRelease(true, true), "True FSE must leave DXGI fullscreen before minimizing");
	Check(!ShouldMinimizeBeforeDisplayRelease(false, false), "Native mode keeps the existing order");
}

} // namespace

int main()
{
	TestIconicWindowReleasesDisplayMode();
	TestMinimizeBeforeModeRelease();
	TestAntiAfkSpoofedForegroundAltTabOutFse();
	TestCancelledAltTabAndRapidBounceInvariants();
	TestHiddenLauncherWindow();
	TestRadmirUnfocusedBootAndNormalFseExitInvariants();

	if (g_fails == 0) {
		printf("[PASS] alttab_focus_regression: all Issue #25 Alt+Tab & Anti-AFK focus invariants verified\n");
		return 0;
	}
	fprintf(stderr, "[FAIL] alttab_focus_regression: %d check(s) failed\n", g_fails);
	return 1;
}
