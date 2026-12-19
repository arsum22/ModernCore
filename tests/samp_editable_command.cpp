// Copyright (c) 2026 Softik Inquisitor (https://t.me/softik_inquisitor). SPDX-License-Identifier: CC-BY-NC-SA-4.0.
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
#include "core/samp_detect.cpp"
#include "ui/overlay_controller.h"
#include "ui/overlay_model.h"

namespace {

using CommandHandler = void (__cdecl *)(const char *);
constexpr int kNativeCapacity = 144;

struct InputFixture {
	uint32_t header[3];
	CommandHandler handlers[kNativeCapacity];
	char names[kNativeCapacity][33];
	int count;
};

static_assert(offsetof(InputFixture, handlers) == 0xCu);
static_assert(offsetof(InputFixture, names) == 0x24Cu);
static_assert(offsetof(InputFixture, count) == 0x14DCu);

void __cdecl GambitCommand(const char *) {}

void __fastcall AddCommand(void *self, void *, const char *name, CommandHandler handler)
{
	auto &input = *static_cast<InputFixture *>(self);
	if (input.count >= kNativeCapacity || strlen(name) >= 32u) return;
	const int idx = input.count++;
	input.handlers[idx] = handler;
	strcpy_s(input.names[idx], name);
}

} // namespace

int main()
{
	using namespace mc;
	InputFixture client{};
	AddCommand(&client, nullptr, "mc", &GambitCommand);
	void *obj = &client;
	g_samp.detected = true;
	g_samp.hasNativeCommandTable = true;
	g_samp.pInputPtr = &obj;
	g_samp.fnInputAddCmd = reinterpret_cast<uintptr_t>(&AddCommand);

	using Result = SampCommandEditResult;
	ui::TryRegisterMcCommand();
	if (client.count != 1 || client.handlers[0] != &GambitCommand ||
	    strcmp(client.names[0], "mc") != 0 || ui::IsMcCommandRegistered()) {
		std::fprintf(stderr, "[FAIL] ModernCore added a second /mc alongside the client's command (%d registrations)\n", client.count);
		return 1;
	}
	if (ui::ApplyMcCommandName("modern") != Result::Applied || client.count != 2 ||
	    client.handlers[0] != &GambitCommand || strcmp(client.names[1], "modern") != 0 ||
	    !ui::IsMcCommandRegistered())
		return 2;
	const auto modernCore = client.handlers[1];
	if (!modernCore || modernCore == &GambitCommand) return 3;
	if (ui::ApplyMcCommandName("MC") != Result::NameInUse ||
	    ui::ApplyMcCommandName("two words") != Result::InvalidName ||
	    strcmp(g_cfg.chatCommandName, "modern") != 0 || strcmp(client.names[1], "modern") != 0)
		return 4;

	InputFixture reconnected{};
	obj = &reconnected;
	AddCommand(&reconnected, nullptr, "local", &GambitCommand);
	if (!ui::TryRegisterMcCommand() || !ui::TryRegisterMcCommand() || reconnected.count != 2 ||
	    reconnected.handlers[1] != modernCore || strcmp(reconnected.names[1], "modern") != 0 ||
	    ui::ApplyMcCommandName("mc") != Result::Applied || strcmp(reconnected.names[1], "mc") != 0)
		return 5;

	AddCommand(&reconnected, nullptr, "mc", &GambitCommand);
	if (ui::ApplyMcCommandName("settings") != Result::Applied || reconnected.count != 3 ||
	    strcmp(reconnected.names[1], "settings") != 0 || reconnected.handlers[1] != modernCore ||
	    strcmp(reconnected.names[2], "mc") != 0 || reconnected.handlers[2] != &GambitCommand)
		return 6;
	reconnected.count = kNativeCapacity;
	if (ui::ApplyMcCommandName("display") != Result::Applied ||
	    reconnected.count != kNativeCapacity || strcmp(reconnected.names[1], "display") != 0)
		return 7;
	reconnected.handlers[1] = &GambitCommand;
	if (ui::ApplyMcCommandName("settings") != Result::TableFull || strcmp(g_cfg.chatCommandName, "display") != 0)
		return 8;

	char help[96]{};
	ui::FormatMcCommandText(help, sizeof(help), "/mc fps, /mc hud", g_cfg.chatCommandName);
	if (strcmp(help, "/display fps, /display hud") != 0) return 9;
	constexpr uint32_t viewports[][2] = {{1920u, 1080u}, {1366u, 768u}, {800u, 600u}, {640u, 480u}};
	for (const auto &viewport : viewports) {
		ui::DrawerLayout layout{};
		ui::ComputeDrawerLayout(viewport[0], viewport[1], layout, nullptr);
		const auto &hotkey = layout.rows[static_cast<int>(ui::SettingId::MenuHotkey)].rowRect;
		const auto &command = layout.rows[static_cast<int>(ui::SettingId::ChatCommand)].inputRect;
		const auto &reset = layout.rows[static_cast<int>(ui::SettingId::ResetDefaults)].actionRect;
		if (command.w <= 0.0f || command.y < hotkey.y + hotkey.h || reset.y + reset.h > layout.socialSecY) {
			std::fprintf(stderr, "[FAIL] Editable command row does not fit the %ux%u drawer\n", viewport[0], viewport[1]);
			return 10;
		}
	}
	std::puts("Editable chat command preserves the client's commands and survives reconnect");
	return 0;
}
