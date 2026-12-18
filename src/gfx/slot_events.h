// Copyright (c) 2026 Softik Inquisitor (https://t.me/softik_inquisitor). SPDX-License-Identifier: CC-BY-NC-SA-4.0 (see LICENSE).
#pragma once

#include <windows.h>

namespace mc::gfx {

template<int N>
struct SlotEvents {
	HANDLE free[N]{}; // [Atomic: RenderThread->SimThread] contiguous for MsgWaitForMultipleObjects
	HANDLE executed[N]{}; // [Atomic: RenderThread->SimThread]

	bool Init()
	{
		for (int i = 0; i < N; ++i) {
			free[i] = CreateEventW(nullptr, TRUE, TRUE, nullptr);
			executed[i] = CreateEventW(nullptr, TRUE, FALSE, nullptr);
			if (!free[i] || !executed[i]) {
				Shutdown();
				return false;
			}
		}
		return true;
	}

	HANDLE Begin(int slot, bool async)
	{
		ResetEvent(free[slot]);
		if (async) return nullptr;
		ResetEvent(executed[slot]);
		return executed[slot];
	}

	// An executed frame may remain pinned for replay until the next simulation frame.
	static void Complete(HANDLE event)
	{
		if (event) SetEvent(event);
	}

	void Shutdown()
	{
		for (int i = 0; i < N; ++i) {
			if (free[i]) { CloseHandle(free[i]); free[i] = nullptr; }
			if (executed[i]) { CloseHandle(executed[i]); executed[i] = nullptr; }
		}
	}
};

} // namespace mc
