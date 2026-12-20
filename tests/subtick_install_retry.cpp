// Copyright (c) 2026 Softik Inquisitor (https://t.me/softik_inquisitor). SPDX-License-Identifier: CC-BY-NC-SA-4.0 (see LICENSE).
#pragma comment(lib, "build/obj/moderncore_test.lib")
#pragma comment(lib, "delayimp.lib")
#pragma comment(lib, "user32.lib")
#pragma comment(lib, "gdi32.lib")
#pragma comment(lib, "kernel32.lib")
#pragma comment(lib, "advapi32.lib")
#pragma comment(lib, "shell32.lib")
#pragma comment(lib, "psapi.lib")
#pragma comment(lib, "winmm.lib")
#pragma comment(lib, "dxgi.lib")
#pragma comment(lib, "d3d11.lib")
#pragma comment(lib, "dxguid.lib")
#pragma comment(lib, "d3dcompiler.lib")
#pragma comment(lib, "winhttp.lib")
#include "core/patch.h"
#include <windows.h>
#include <mmsystem.h>
#include <cstdio>

namespace {
uint8_t timerSite[5]{}, jumpSite[5]{}, lateSite[5]{};
unsigned calls = 0;

void __cdecl OriginalTimer(float)
{
	++calls;
}

void SetSite(uint8_t *site, uint8_t opcode, uintptr_t target)
{
	const uint32_t delta = target - reinterpret_cast<uintptr_t>(site + 5);
	site[0] = opcode;
	memcpy(site + 1, &delta, sizeof(delta));
}

// Only the synthetic sites are writable. The idle call remains unavailable on every attempt.
BOOL ProtectTestSite(void *site, size_t size, DWORD, DWORD *old)
{
	*old = PAGE_READWRITE;
	return size == 5 && (site == timerSite || site == jumpSite || site == lateSite);
}
}

#define IsGta10US() true
#define VirtualProtect ProtectTestSite
#include "sim/subtick_engine.cpp"
#undef VirtualProtect
#undef IsGta10US

int main()
{
	using namespace mc::sim;
	const uintptr_t realTimer = reinterpret_cast<uintptr_t>(&OriginalTimer);
	const uintptr_t timerHook = reinterpret_cast<uintptr_t>(&HookedTimerUpdateVariables);
	uint8_t inactive[5]{};
	for (auto &g : g_guards) g.site = reinterpret_cast<uintptr_t>(inactive);
	g_guards[0].site = reinterpret_cast<uintptr_t>(lateSite);
	auto &timer = g_guards[6];
	auto &jump = g_guards[5];
	timer.site = reinterpret_cast<uintptr_t>(timerSite);
	jump.site = reinterpret_cast<uintptr_t>(jumpSite);
	SetSite(timerSite, 0xE8, realTimer);
	SetSite(jumpSite, 0xE9, realTimer);
	if (InstallSubtickEngine() || !timer.installed || !jump.installed || timer.origTarget != realTimer ||
	    ReadRel32Target(timer.site, timer.opcode) != timerHook) return 1;

	// DecoupledLoop::Install and device initialization both attempt installation.
	const HANDLE wait = g_waitTimer;
	InstallSubtickEngine();
	if (timer.origTarget == timerHook) {
		std::puts("FAIL: timer would call itself after a partial install");
		return 2;
	}
	if (timer.origTarget != realTimer || jump.origTarget != realTimer || g_waitTimer != wait) return 3;
	HookedTimerUpdateVariables(1.0f);
	if (calls != 1) return 4;

	// A later mod can have saved our callback. Rebinding through it would form a cycle.
	const uintptr_t laterHook = reinterpret_cast<uintptr_t>(&GuardPreRenderWater);
	SetSite(timerSite, 0xE8, laterHook);
	SetSite(lateSite, 0xE8, realTimer);
	InstallSubtickEngine();
	if (timer.origTarget != realTimer || ReadRel32Target(timer.site, timer.opcode) != laterHook ||
	    !g_guards[0].installed || g_guards[0].origTarget != realTimer) return 5;
	ShutdownSubtickEngine();
	std::puts("PASS: original timer and later hooks preserved across retries");
	return 0;
}
