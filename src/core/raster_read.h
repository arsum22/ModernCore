// Copyright (c) 2026 Softik Inquisitor (https://t.me/softik_inquisitor). SPDX-License-Identifier: CC-BY-NC-SA-4.0 (see LICENSE).
#pragma once
#include "gta_addrs.h"
#include "patch.h"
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

// SAMPFUNCS forwards GetRenderTargetData. Its own return address alone cannot identify the consumer.
template<class Read>
uintptr_t ForwardedRasterRead(uintptr_t caller, uintptr_t frame, uintptr_t src, uintptr_t dst,
                              const EnvInfo &env, uintptr_t begin, uintptr_t end, Read read)
{
	if (!env.hasSAMPFUNCS || !env.hasArizona || !env.isGta10US || env.hasAmazing) return 0;
	constexpr uint8_t dispatch[] = {
		0xFF, 0x74, 0x24, 0x2C, 0xFF, 0x74, 0x24, 0x2C, 0x8B, 0x01, 0x51, 0xFF,
		0x90, 0x80, 0x00, 0x00, 0x00, 0x5E, 0x83, 0xC4, 0x1C, 0xC2, 0x0C, 0x00
	};
	constexpr size_t before = 17;
	if (!begin || caller < begin || caller - begin < before || caller >= end || end - caller < sizeof(dispatch) - before)
		return 0;
	uint8_t actual[sizeof(dispatch)]{};
	if (!read(reinterpret_cast<const void *>(caller - before), actual, sizeof(actual)) ||
	    std::memcmp(dispatch, actual, sizeof(actual)) != 0) return 0;

	// x86 stdcall returns past this + both surfaces. The verified epilogue pops ESI and 0x1C local bytes.
	static_assert(sizeof(uintptr_t) == 4);
	constexpr size_t outer = 4 * sizeof(uintptr_t) + sizeof(uintptr_t) + 0x1C;
	uintptr_t args[4]{};
	if (!frame || frame > UINTPTR_MAX - outer - sizeof(args) ||
	    !read(reinterpret_cast<const void *>(frame + outer), args, sizeof(args)) ||
	    args[2] != src || args[3] != dst) return 0;
	return MatchesRasterRead(args[0], env, read) ? args[0] : 0;
}

inline uintptr_t RasterReadOrigin(uintptr_t caller, uintptr_t frame, uintptr_t src, uintptr_t dst)
{
	const auto &env = SentinelEnv();
	if (MatchesRasterRead(caller, env, SafeReadBytes)) return caller;
	if (!env.hasArizona || !env.hasSAMPFUNCS || !env.isGta10US || env.hasAmazing) return 0;
	uintptr_t begin = 0, end = 0;
	if (!GetModuleImageRange(GetModuleHandleW(L"SAMPFUNCS.asi"), begin, end)) return 0;
	return ForwardedRasterRead(caller, frame, src, dst, env, begin, end, SafeReadBytes);
}

} // namespace mc
