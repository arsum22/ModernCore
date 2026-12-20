// Copyright (c) 2026 Softik Inquisitor (https://t.me/softik_inquisitor). SPDX-License-Identifier: CC-BY-NC-SA-4.0 (see LICENSE).
#pragma once

#include <stdint.h>

namespace mc::sim {

// The subtick engine does not hook CGame::Process itself: it rewrites two five-byte
// call sites (0x53ECBD -> CGame::Process and 0x53C077 -> the gameProcessEvent target)
// and forwards to whatever target the site held before. Third-party plugins
// (plugin-sdk based mods, MoonLoader, SAMPFUNCS, CLEO wrappers, RH_Cheat) rewrite the
// very same bytes, so the previous target has to be remembered and called back, or the
// plugin is loaded but never ticks: the script is alive and does nothing, with no error
// anywhere. PlanChainNote() is the pure placement decision behind that bookkeeping.
enum class ChainAction : uint8_t {
	Ignored,     // no target to chain (the site was already ours)
	AlreadyFirst,// the site still points at our own bridge: nothing to remember
	Added,       // new third-party target becomes chain[0]
	Promoted,    // known target moved back to chain[0], earlier entries keep their order after it
	Full         // no free slot: the caller must report the drop instead of failing silently
};

inline const char *ChainActionName(ChainAction action)
{
	switch (action) {
	case ChainAction::Ignored:      return "ignored";
	case ChainAction::AlreadyFirst: return "already-head";
	case ChainAction::Added:        return "added";
	case ChainAction::Promoted:     return "promoted";
	case ChainAction::Full:         return "full";
	}
	return "unknown";
}

struct ChainPlan {
	ChainAction action   = ChainAction::Ignored;
	int         existing = -1; // index of a known target, -1 when it is new
	int         keep     = 0;  // entries that survive from `existing` to the tail
	int         newLen   = 0;  // chain length after the plan is applied
};

// len        current number of remembered targets
// cap        kMaxChain
// existing   index of `target` inside the chain, or -1 when it is not remembered yet
inline ChainPlan PlanChainNote(int len, int cap, int existing)
{
	ChainPlan plan{};
	if (len < 0) len = 0;
	if (existing < 0) {
		if (len >= cap) {
			plan.action = ChainAction::Full;
			plan.newLen = len;
			return plan;
		}
		plan.action = ChainAction::Added;
		plan.newLen = len + 1;
		return plan;
	}
	if (existing == 0) {
		plan.action   = ChainAction::AlreadyFirst;
		plan.existing = 0;
		plan.newLen   = len;
		return plan;
	}
	// The known target (and everything behind it) is promoted to the head; entries in
	// front of it are older tail-callers that reached us through it and are dropped.
	plan.action   = ChainAction::Promoted;
	plan.existing = existing;
	plan.keep     = len - existing;
	plan.newLen   = plan.keep;
	return plan;
}

// True when the chain was materialised with room left, i.e. the next unknown target can
// still be remembered. Used to warn once per chain instead of on every refused install.
inline bool ChainHasRoom(int len, int cap)
{
	return len >= 0 && len < cap;
}

} // namespace mc::sim
