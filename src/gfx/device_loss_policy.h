// Copyright (c) 2026 Softik Inquisitor (https://t.me/softik_inquisitor). SPDX-License-Identifier: CC-BY-NC-SA-4.0 (see LICENSE).
#pragma once

#include <atomic>
#include <stdint.h>

namespace mc::gfx {

// A D3D11 device is only gone for good when D3D reports a removal reason. A failed ResizeBuffers, an
// exhausted swap-chain recreate budget or one texture creation seeing a MUX/display transition can
// latch "device removed" while the device is still perfectly usable - and nothing ever cleared that
// flag, so every later IDirect3DDevice9::Reset returned D3DERR_DEVICELOST and the plugin stayed on the
// native path until the game was restarted. That is the "only a rejoin helps" shape of #155/#162.
inline bool IsPermanentDeviceLoss(int32_t removedReason)
{
	return removedReason < 0; // FAILED(): only a real removal/reset/hang reason is final.
}

// Bounded recovery, attempted only from the game's own Reset: a soft loss is retried, a permanent one
// is not. Failures are counted so a device that keeps dying cannot spin the swap chain forever.
struct DeviceLossRecovery {
	static constexpr uint32_t kMaxAttempts = 3u;

	// Noticed on the render/present thread, consumed on the game's Reset thread.
	std::atomic<uint32_t> attempts{0u};
	std::atomic<bool>     softLoss{false}; // Object loss noticed, but the device itself may still be alive.

	bool ShouldAttempt() const
	{
		return softLoss.load(std::memory_order_acquire) &&
		       attempts.load(std::memory_order_acquire) < kMaxAttempts;
	}
	void NoteLoss(bool permanent) { softLoss.store(!permanent, std::memory_order_release); }
	void NoteAttempt() { attempts.fetch_add(1u, std::memory_order_acq_rel); }
	void Reset()
	{
		attempts.store(0u, std::memory_order_release);
		softLoss.store(false, std::memory_order_release);
	}
};

} // namespace mc::gfx
