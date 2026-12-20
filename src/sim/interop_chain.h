// Copyright (c) 2026 Softik Inquisitor (https://t.me/softik_inquisitor). SPDX-License-Identifier: CC-BY-NC-SA-4.0 (see LICENSE).
#pragma once

#include <stdint.h>

namespace mc::sim {

enum class ChainAction : uint8_t { AlreadyFirst, Added, Promoted, Full };

struct ChainPlan {
	ChainAction action;
	int existing;
	int keep;
	int newLen;
};

constexpr bool ChainHasRoom(int len, int cap)
{
	return len >= 0 && len < cap;
}

constexpr ChainPlan PlanChainNote(int len, int cap, int existing)
{
	if (len < 0) len = 0;
	if (len > cap || existing >= len || (existing < 0 && !ChainHasRoom(len, cap)))
		return {ChainAction::Full, -1, 0, len};
	if (existing < 0) return {ChainAction::Added, -1, 0, len + 1};
	if (existing == 0) return {ChainAction::AlreadyFirst, 0, len, len};

	// A restored delegate already forwards to its tail. Keeping the old prefix could call it twice.
	return {ChainAction::Promoted, existing, len - existing, len - existing};
}

} // namespace mc::sim
