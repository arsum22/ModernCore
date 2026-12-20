// Copyright (c) 2026 Softik Inquisitor (https://t.me/softik_inquisitor). SPDX-License-Identifier: CC-BY-NC-SA-4.0 (see LICENSE).
#pragma once

#include <windows.h>
#include <cstdint>
#include <cstdio>
#include <initializer_list>

namespace mc {

// Reports use relative offsets and known client names. Never serialize paths or private addresses.
inline void DescribeClientSite(uintptr_t site, char *out, size_t capacity)
{
	HMODULE module = nullptr;
	if (!site || !GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS |
	        GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT, reinterpret_cast<LPCWSTR>(site), &module)) {
		_snprintf_s(out, capacity, _TRUNCATE, "unknown");
		return;
	}
	const char *label = "other";
	if (module == GetModuleHandleW(nullptr)) label = "game";
	else {
		for (const char *name : {"samp.dll", "arizona.asi", "core.asi", "libcef.asi", "SilentPatchSA.asi",
		                         "SAMPFUNCS.asi", "modloader.asi", "$fastman92limitAdjuster.asi",
		                         "vorbisfile.dll", "d3dx9_43.dll", "d3dx9_42.dll", "d3dx9_25.dll"}) {
			if (module == GetModuleHandleA(name)) { label = name; break; }
		}
	}
	_snprintf_s(out, capacity, _TRUNCATE, "%s+0x%X", label, static_cast<unsigned>(site - reinterpret_cast<uintptr_t>(module)));
}

} // namespace mc
