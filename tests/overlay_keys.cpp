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
#include "core/config.h"
#include "core/telemetry.h"
#include "ui/overlay_controller.h"
#include <cstdio>
#include <initializer_list>

int main()
{
	int failures = 0;
	auto check = [&](UINT msg, WPARAM key, LPARAM flags, bool expected) {
		const bool consumed = mc::ui::HandleOverlayWndProc(nullptr, msg, key, flags);
		if (consumed != expected) {
			std::printf("FAIL hotkey=%u key=%u msg=%u consumed=%d\n",
			            mc::g_cfg.hudToggleVk, static_cast<unsigned>(key), msg, consumed);
			++failures;
		}
	};
	mc::UiSetMenuOpen(false);
	constexpr LPARAM alt = 1 << 29;
	constexpr LPARAM repeat = 1 << 30;
	for (unsigned toggle : { 0u, static_cast<unsigned>(VK_F12) }) {
		mc::g_cfg.hudToggleVk = toggle;
		for (unsigned key : { VK_F9, int('W'), int('A'), int('S'), int('D') }) {
			check(WM_KEYDOWN, key, 0, false);
			check(WM_KEYUP, key, 0, false);
			check(WM_SYSKEYDOWN, key, alt, false);
			check(WM_SYSKEYUP, key, alt, false);
		}
	}
	for (unsigned toggle : { VK_F9, VK_F12 }) {
		mc::g_cfg.hudToggleVk = toggle;
		// Repeat messages exercise binding ownership without opening a real menu or taking the system cursor.
		check(WM_KEYDOWN, toggle, repeat, true);
		check(WM_KEYUP, toggle, 0, true);
		check(WM_SYSKEYDOWN, toggle, alt, false);
		check(WM_SYSKEYUP, toggle, alt, false);
	}
	// Multi-key combo: pressing only one key must not consume it when partner keys are not held.
	{
		const uint32_t combo[3] = { VK_CONTROL, VK_SHIFT, VK_F12 };
		mc::SetHudToggleCombo(combo, 3u);
		check(WM_KEYDOWN, VK_F12, repeat, false);
		check(WM_KEYUP, VK_F12, 0, false);
		check(WM_KEYDOWN, VK_CONTROL, repeat, false);
		check(WM_KEYUP, VK_CONTROL, 0, false);
	}
	std::printf("Overlay key ownership: %d failures\n", failures);
	return failures != 0;
}
