// Copyright (c) 2026 Softik Inquisitor (https://t.me/softik_inquisitor). SPDX-License-Identifier: CC-BY-NC-SA-4.0 (see LICENSE).
#include "ped_col_light.h"
#include "cpu_opt_gta.h"
#include "../core/gta_addrs.h"
#include "../core/log.h"
#include "../core/patch.h"

#include <cstring>

namespace mc::sim {
namespace {

void *g_railLerp = nullptr;   // [SimThread] installed before gameplay
void *g_railDirect = nullptr; // [SimThread] installed before gameplay

void __fastcall UpdateRailLighting(uint8_t *contact, const float *previous)
{
	contact[2] = RepairRailLighting(contact[0], contact[2], *previous);
}

// CPed's ground CColPoint has surface B at ESP+87h and lighting B at ESP+89h.
// The call, flags and three scratch registers add 14h. Keep the original x87 computation and any chained load.
__declspec(naked) void PrepareRailContact()
{
	__asm {
		pushfd
		cmp  byte ptr [esp + 0x8f], kRailTrack
		jne  done
		push eax
		push ecx
		push edx
		lea  ecx, [esp + 0x9b]
		lea  edx, [esi + 0x12c]
		call UpdateRailLighting
		pop  edx
		pop  ecx
		pop  eax
	done:
		popfd
		ret
	}
}

__declspec(naked) void HkPedColLitLerp()
{
	__asm {
		call PrepareRailContact
		jmp dword ptr [g_railLerp]
	}
}

__declspec(naked) void HkPedColLitDirect()
{
	__asm {
		call PrepareRailContact
		jmp dword ptr [g_railDirect]
	}
}

} // namespace

bool InstallPedNoColLightFix()
{
	if (g_railLerp || g_railDirect) return g_railLerp && g_railDirect;
	if (!IsGta10US()) return false;
	static constexpr uint8_t kLoad[8] = {0x0F, 0xB6, 0x84, 0x24, 0x89, 0x00, 0x00, 0x00};
	const uintptr_t sites[] = {gta::kPedGroundColLitLerp, gta::kPedGroundColLitDirect};
	uint8_t before[2][8]{};
	for (int i = 0; i < 2; ++i) {
		const auto *p = reinterpret_cast<const void *>(sites[i]);
		if (!SafeReadBytes(p, before[i], sizeof(kLoad))) {
			LogWarn("PedColLight: unreadable ground probe %d", i);
			return false;
		}
		if (memcmp(before[i], kLoad, sizeof(kLoad)) == 0) continue;
		if (before[i][0] == 0xE9) {
			int32_t rel{};
			memcpy(&rel, before[i] + 1, sizeof(rel));
			const uintptr_t target = sites[i] + 5u + static_cast<uintptr_t>(rel);
			if (target - sites[0] >= sizeof(kLoad) && target - sites[1] >= sizeof(kLoad) &&
			    ValidateJumpChainExecutable(reinterpret_cast<void *>(target))) continue;
		}
		LogWarn("PedColLight: unsupported ground probe %d", i);
		return false;
	}
	if (!PatchTrampoline(sites[0], sizeof(kLoad), kLoad, reinterpret_cast<void *>(&HkPedColLitLerp), &g_railLerp)) {
		g_railLerp = nullptr;
		LogWarn("PedColLight: cannot install smooth contact");
		return false;
	}
	if (!PatchTrampoline(sites[1], sizeof(kLoad), kLoad, reinterpret_cast<void *>(&HkPedColLitDirect), &g_railDirect)) {
		g_railDirect = nullptr;
		const bool chained = before[0][0] == 0xE9;
		const uint32_t rel = reinterpret_cast<uintptr_t>(&HkPedColLitLerp) - sites[0] - 5u;
		uint8_t installed[8] = {0xE9, 0, 0, 0, 0, 0x90, 0x90, 0x90};
		memcpy(installed + 1, &rel, sizeof(rel));
		const bool restored = PatchBytes(sites[0], installed, before[0], chained ? 5u : sizeof(kLoad));
		if (restored) {
			if (!chained) VirtualFree(g_railLerp, 0, MEM_RELEASE);
			g_railLerp = nullptr;
		}
		LogWarn("PedColLight: cannot install direct contact, smooth rollback=%d", restored);
		return false;
	}
	LogInfo("PedColLight: rail night lighting enabled (chained=%d/%d)", before[0][0] == 0xE9, before[1][0] == 0xE9);
	return true;
}

} // namespace mc::sim
