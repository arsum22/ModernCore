// Copyright (c) 2026 Softik Inquisitor (https://t.me/softik_inquisitor). SPDX-License-Identifier: CC-BY-NC-SA-4.0 (see LICENSE).
#pragma once
#include <cstdint>

namespace mc::retained {

// A normal rejection after a partially captured atomic must also undo its texture override.
template<class Draws, class Device>
struct DrawRollback {
	Draws &target;
	Device &device;
	uint32_t startCount;
	bool armed = true;

	~DrawRollback()
	{
		if (!armed) return;
		target.resize(startCount);
		device.RestoreProxyTex0IfDirty();
	}
};

} // namespace mc::retained
