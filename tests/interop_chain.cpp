// Copyright (c) 2026 Softik Inquisitor. SPDX-License-Identifier: CC-BY-NC-SA-4.0 (see LICENSE).
#include <cstdio>
#include "sim/interop_chain.h"

static int failures;
static void Check(bool value, const char *message)
{
	if (!value) { ++failures; printf("FAIL %s\n", message); }
}

using mc::sim::ChainAction;
using mc::sim::ChainPlan;
using mc::sim::PlanChainNote;

int main()
{
	// A fresh site: the plugin target becomes chain[0] and is remembered.
	ChainPlan plan = PlanChainNote(0, 8, -1);
	Check(plan.action == ChainAction::Added, "first foreign target must be added");
	Check(plan.newLen == 1, "first foreign target grows the chain to one entry");

	// Same target seen again at the head: no duplicate, no growth.
	plan = PlanChainNote(3, 8, 0);
	Check(plan.action == ChainAction::AlreadyFirst, "head target must not be duplicated");
	Check(plan.newLen == 3, "head target must not change the chain length");

	// An older entry resurfacing at the site is promoted, the entries in front of it are dropped
	// (they only ever reached us through it) and everything behind it keeps its order.
	plan = PlanChainNote(5, 8, 2);
	Check(plan.action == ChainAction::Promoted, "known tail target must be promoted");
	Check(plan.existing == 2, "promotion must report the source index");
	Check(plan.keep == 3, "promotion must keep the promoted target and its tail");
	Check(plan.newLen == 3, "promotion must shrink the chain to the promoted suffix");

	// Exercise capacity independently of the production limit.
	plan = PlanChainNote(8, 8, -1);
	Check(plan.action == ChainAction::Full, "a ninth unknown target must be reported as full");
	Check(plan.newLen == 8, "a full chain must not grow past its capacity");

	// One free slot is enough.
	plan = PlanChainNote(7, 8, -1);
	Check(plan.action == ChainAction::Added, "an eighth unknown target must still fit");
	Check(plan.newLen == 8, "the eighth target fills the chain");

	// Degenerate inputs must not corrupt the bookkeeping.
	plan = PlanChainNote(-3, 8, -1);
	Check(plan.action == ChainAction::Added, "a negative length must be treated as empty");
	Check(plan.newLen == 1, "a negative length must not produce a negative chain");
	plan = PlanChainNote(0, 0, -1);
	Check(plan.action == ChainAction::Full, "a zero-capacity chain must refuse instead of overrunning");

	Check(mc::sim::ChainHasRoom(7, 8), "a chain with one free slot still has room");
	Check(!mc::sim::ChainHasRoom(8, 8), "a full chain has no room");
	Check(!mc::sim::ChainHasRoom(9, 8), "an over-full chain has no room");

	Check(PlanChainNote(2, 6, 2).action == ChainAction::Full, "invalid suffix must never reach memmove");
	Check(PlanChainNote(7, 6, 0).action == ChainAction::Full, "oversized chain cannot be promoted");
	return failures ? 1 : 0;
}
