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
#include "core/samp_detect.cpp"

namespace {
int calls[2];
bool transient;
bool wrongName;
void __cdecl OnCommand(const char *) {}
void __fastcall Register(void *, void *, const char *name, void(__cdecl *)(const char *))
{
	const int slot = strcmp(name, "mc") == 0 ? 0 : 1;
	++calls[slot];
	if (slot == 1 && strcmp(name, "fpslimit") != 0) wrongName = true;
	if (slot == 1 && transient) {
		transient = false;
		RaiseException(0xE0000081, 0, 0, nullptr);
	}
}
}

int main()
{
	using namespace mc;
	int first{}, second{};
	void *input = &first;
	g_samp.pInputPtr = &input;
	g_samp.fnInputAddCmd = reinterpret_cast<uintptr_t>(&Register);
	if (!RegisterSampCommand("mc", &OnCommand) || !RegisterSampCommand("fpslimit", &OnCommand)) return 2;
	input = &second;
	transient = true;
	EnsureSampCommandsRegistered();
	EnsureSampCommandsRegistered();
	EnsureSampCommandsRegistered();
	const bool ok = calls[0] == 2 && calls[1] == 3 && !wrongName &&
	                g_regCmds[0].registered && g_regCmds[1].registered;
	printf("command reconnect: mc=%d fpslimit=%d wrongName=%d ok=%d\n",calls[0],calls[1],wrongName,ok);
	return !ok;
}
