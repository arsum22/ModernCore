// Copyright (c) 2026 Softik Inquisitor (https://t.me/softik_inquisitor). SPDX-License-Identifier: CC-BY-NC-SA-4.0 (see LICENSE).
#pragma once
#include "gta_addrs.h"
#include "sentinel.h"

#include <cstring>

namespace mc {

// RenderWare copies an offscreen target to system memory and immediately locks its pixels.
template<class Read>
bool MatchesRasterRead(uintptr_t caller, const EnvInfo &env, Read read)
{
	if (caller != gta::kRasterReadReturn || !env.isGta10US || !env.hasArizona || env.hasAmazing) return false;
	constexpr uint8_t calls[] = {
		0xFF, 0x92, 0x80, 0x00, 0x00, 0x00, 0x3B, 0xEE, 0x75, 0x40, 0x8B, 0x4C, 0x24, 0x14, 0x8B,
		0x07, 0x8B, 0x10, 0x51, 0x6A, 0x00, 0x8D, 0x4B, 0x10, 0x51, 0x50, 0xFF, 0x52, 0x34
	};
	uint8_t actual[sizeof(calls)]{};
	return read(reinterpret_cast<const void *>(caller - 6), actual, sizeof(actual)) &&
	       std::memcmp(calls, actual, sizeof(actual)) == 0;
}

} // namespace mc
