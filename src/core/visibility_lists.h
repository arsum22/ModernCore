// Copyright (c) 2026 Softik Inquisitor (https://t.me/softik_inquisitor). SPDX-License-Identifier: CC-BY-NC-SA-4.0 (see LICENSE).
#pragma once

#include "gta_addrs.h"

#include <string.h>

namespace mc::gta {

struct VisibilityOperands {
	uintptr_t array = 0;
	uintptr_t counter = 0;
};

inline bool ReadVisibilityOperands(const uint8_t *load, VisibilityOperands &ops)
{
	// 1.0 US uses mov ecx,[esi*4+array], a virtual call and mov eax,[counter] in all four loops.
	if (load[0] != 0x8B || load[1] != 0x0C || load[2] != 0xB5 || load[12] != 0xA1) return false;
	uint32_t array, counter;
	memcpy(&array, load + 3, 4);
	memcpy(&counter, load + 13, 4);
	if (array < 0x10000u || counter < 0x10000u) return false;
	ops = { array, counter };
	return true;
}

constexpr int32_t VisibilityCount(uintptr_t base, int32_t count)
{
	// Only the original arrays are adjacent. Applying their limits to relocated arrays loses real entities.
	if (count <= 0 || base < 0x10000u) return 0;
	uintptr_t end = 0;
	switch (base) {
	case kInVisibleEntitiesArray: end = kVisibleSuperLodsArray; break;
	case kVisibleSuperLodsArray: end = kVisibleLodsArray; break;
	case kVisibleLodsArray: end = kVisibleEntitiesArray; break;
	case kVisibleEntitiesArray: end = kVisibleSuperLodsCount; break;
	default: return static_cast<uint32_t>(count) <= (UINT32_MAX - base) / 4u ? count : 0;
	}
	const int32_t capacity = static_cast<int32_t>((end - base) / 4u);
	return count > capacity ? capacity : count;
}

template <typename Visitor>
inline void VisitVisibilityList(uintptr_t base, uint8_t *const *entries, int32_t count, Visitor visit)
{
	const int32_t end = VisibilityCount(base, count);
	for (int32_t i = 0; i < end; ++i) {
		uint8_t *ent = entries[i];
		if (reinterpret_cast<uintptr_t>(ent) >= 0x10000u)
			visit(ent);
	}
}

} // namespace mc::gta
