// Copyright (c) 2026 Softik Inquisitor (https://t.me/softik_inquisitor). SPDX-License-Identifier: CC-BY-NC-SA-4.0 (see LICENSE).
#include "../src/core/delay_load_guard.h"

#include <cstdio>

namespace {

int g_failures = 0;

void Check(bool cond, const char *msg)
{
	if (!cond) {
		std::fprintf(stderr, "FAIL: %s\n", msg);
		++g_failures;
	}
}

} // namespace

int main()
{
	DWORD err = 0xDEADBEEFu;
	Check(mc::EnsureDelayLoadDll(L"kernel32.dll", &err) && err == ERROR_SUCCESS,
	      "already-loaded system DLL succeeds with ERROR_SUCCESS");

	err = 0u;
	Check(!mc::EnsureDelayLoadDll(L"mc_nonexistent_delay_load_probe_9a7f.dll", &err) && err != ERROR_SUCCESS,
	      "missing DLL returns false cleanly instead of throwing 0xC06D007E");

	err = 0u;
	Check(!mc::EnsureDelayLoadDll(nullptr, &err) && err == ERROR_INVALID_PARAMETER,
	      "null DLL name fails cleanly with ERROR_INVALID_PARAMETER");

	err = 0u;
	Check(!mc::EnsureDelayLoadDll(L"", &err) && err == ERROR_INVALID_PARAMETER,
	      "empty DLL name fails cleanly with ERROR_INVALID_PARAMETER");

	if (!g_failures) std::puts("Delay load guard: PASS");
	return g_failures ? 1 : 0;
}
