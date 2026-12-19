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
#include "core/config.cpp"
#include <initializer_list>

static int failures;
static void Check(bool ok, const char *message)
{
	if (ok) return;
	++failures;
	printf("FAIL %s\n", message);
}

int main()
{
	using namespace mc;
	char tmp[MAX_PATH]{};
	if (!GetTempPathA(MAX_PATH, tmp) || !GetTempFileNameA(tmp, "mck", 0, g_iniPath)) return 2;
	struct Cleanup { ~Cleanup() { DeleteFileA(g_iniPath); } } cleanup;

	for (uint32_t key = 0; key <= 254; ++key) {
		char text[16]{};
		FormatVkName(key, text, sizeof(text));
		if (ParseKeyNameToVk(text) != key) {
			printf("FAIL key %u (%s)\n", key, text);
			++failures;
		}
	}
	Check(ParseKeyNameToVk("0") == 0u, "legacy disabled binding");
	for (uint32_t key : { static_cast<uint32_t>('0'), static_cast<uint32_t>(VK_NUMPAD0), 0u }) {
		g_cfg.hudToggleVk = key;
		FormatVkName(key, g_cfg.hudToggleKeyName, sizeof(g_cfg.hudToggleKeyName));
		SaveConfig();
		LoadConfig();
		Check(g_cfg.hudToggleVk == key, "binding changed on reload");
	}
	printf("Menu key failures=%d\n", failures);
	return failures != 0;
}
