// Copyright (c) 2026 Softik Inquisitor (https://t.me/softik_inquisitor). SPDX-License-Identifier: CC-BY-NC-SA-4.0 (see LICENSE).
#include "core/visibility_lists.h"

#include <cstdio>
#include <cstring>
#include <initializer_list>

int main()
{
	using namespace mc::gta;
	int errors = 0;
	auto check = [&](bool ok, const char *name) {
		if (!ok) { ++errors; std::printf("FAIL: %s\n", name); }
	};

	// #76: visible[1002] aliases the LOD count (314), not a CEntity.
	uint8_t *entries[1040]{};
	entries[999] = reinterpret_cast<uint8_t *>(0x20100u);
	entries[1002] = reinterpret_cast<uint8_t *>(314u);
	entries[1038] = reinterpret_cast<uint8_t *>(0x30200u);
	entries[5] = reinterpret_cast<uint8_t *>(0x12u);
	auto visit = [&](uintptr_t base, int32_t n) {
		uint32_t visited = 0;
		VisitVisibilityList(base, entries, n, [&](uint8_t *ent) {
			if (ent == entries[999]) visited |= 1u;
			else if (ent == entries[1038]) visited |= 2u;
			else if (ent == entries[1002]) visited |= 4u;
			else visited |= 8u;
		});
		return visited;
	};
	check(visit(kVisibleEntitiesArray, 1039) == 1, "stock list ended before adjacent counters");
	check(visit(kVisibleEntitiesArray, 1000) == 1, "last legal entity, ignoring invalid slots");
	check(visit(kVisibleEntitiesArray, -1) == 0, "negative count");
	check(visit(0x23600000u, 1039) == 3, "relocated list keeps its extra entries");
	check(visit(0xFFFFFFF0u, 1039) == 0, "32-bit array wrap");
	check(visit(0, 1000) == 0, "null array");
	struct VisibilityRange { uintptr_t base; int32_t capacity; };
	for (const auto &r : { VisibilityRange{0xB745D8u, 150}, VisibilityRange{0xB74830u, 50},
	                      VisibilityRange{0xB748F8u, 1000}, VisibilityRange{0xB75898u, 1000} }) {
		check(VisibilityCount(r.base, r.capacity) == r.capacity, "last legal slot");
		check(VisibilityCount(r.base, r.capacity + 1) == r.capacity, "stock end");
	}
	uint8_t code[] = { 0x8B, 0x0C, 0xB5, 0x98, 0x58, 0xB7, 0, 0x8B, 0x11, 0xFF, 0x52, 0x44,
	                   0xA1, 0x44, 0x68, 0xB7, 0 };
	VisibilityOperands ops{};
	check(ReadVisibilityOperands(code, ops) && ops.array == kVisibleEntitiesArray &&
	      ops.counter == kVisibleEntitiesCount, "initial list");
	const uint32_t newBase = 0x23600000u, newCount = 0x24600000u;
	std::memcpy(code + 3, &newBase, 4);
	std::memcpy(code + 13, &newCount, 4);
	check(ReadVisibilityOperands(code, ops) && ops.array == newBase && ops.counter == newCount,
	      "late relocation follows live operands");
	uint8_t hookedCall[sizeof(code)]{};
	std::memcpy(hookedCall, code, sizeof(code));
	hookedCall[7] = 0xE8u;
	check(!ReadVisibilityOperands(hookedCall, ops), "mod-hooked virtual call site must not be bypassed");
	code[0] = 0xE9u;
	check(!ReadVisibilityOperands(code, ops), "unknown instruction is not an array load");
	if (errors == 0) std::puts("visibility_lists: PASS");
	return errors != 0;
}
