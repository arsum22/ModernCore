// Copyright (c) 2026 Softik Inquisitor (https://t.me/softik_inquisitor). SPDX-License-Identifier: CC-BY-NC-SA-4.0 (see LICENSE).
// Regression test: a device loss that D3D does not consider final must stay recoverable. Before, the
// "device removed" flag was latched forever and IDirect3DDevice9::Reset() bailed out with
// D3DERR_DEVICELOST for the rest of the session, so one transient MUX/resize failure kept the plugin
// on the native path until the game was restarted.
#include "gfx/device_loss_policy.h"

#include <cstdio>
#include <fstream>
#include <string>

using namespace mc::gfx;

namespace {
int g_failures = 0;
void Check(bool cond, const char *what) { if (!cond) { ++g_failures; std::printf("  FAIL: %s\n", what); } }
}

int main()
{
	puts("[device_loss_recovery]");

	// A real removal reason (any FAILED HRESULT) is final: no recovery attempts.
	Check(IsPermanentDeviceLoss(static_cast<int32_t>(0x887A0005u)), "DEVICE_REMOVED is permanent");
	Check(IsPermanentDeviceLoss(static_cast<int32_t>(0x887A0007u)), "DEVICE_RESET is permanent");
	Check(!IsPermanentDeviceLoss(0), "S_OK means the device object is still alive");
	Check(!IsPermanentDeviceLoss(static_cast<int32_t>(0x887A0020u) & 0x7FFFFFFF), "a non-failure status is not permanent");

	DeviceLossRecovery rec;
	Check(!rec.ShouldAttempt(), "nothing to recover before a loss is noticed");

	rec.NoteLoss(false);
	Check(rec.ShouldAttempt(), "a soft loss is recoverable");
	for (uint32_t i = 0u; i < DeviceLossRecovery::kMaxAttempts; ++i) {
		Check(rec.ShouldAttempt(), "attempts stay enabled up to the budget");
		rec.NoteAttempt();
	}
	Check(!rec.ShouldAttempt(), "the budget is bounded so a dying device cannot spin forever");

	rec.Reset();
	Check(!rec.ShouldAttempt() && rec.attempts == 0u, "a successful recovery clears the budget");
	rec.NoteLoss(false);
	Check(rec.ShouldAttempt(), "a later independent loss gets a fresh budget");

	// Structural guard: the reset path must consult the policy instead of bailing out unconditionally.
	{
		std::ifstream f("src/gfx/d3d11_device_core.cpp", std::ios::binary);
		if (f) {
			std::string src((std::istreambuf_iterator<char>(f)), std::istreambuf_iterator<char>());
			Check(src.find("TryRecoverFromSoftLoss") != std::string::npos,
			      "ResetInternal asks the presenter to recover a soft loss");
		}
	}

	if (g_failures) { std::printf("[device_loss_recovery] %d failure(s)\n", g_failures); return 1; }
	puts("[device_loss_recovery] OK");
	return 0;
}
