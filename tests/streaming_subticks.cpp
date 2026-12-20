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
#include "sim/subtick_engine.cpp"
#include <cstdio>

namespace {
int pending, full, steps;

void __cdecl FullUpdate()
{
	++full;
}

bool CheckSectorSites()
{
	using namespace mc::gta;
	constexpr uintptr_t base = 0x04CA0000;
	uintptr_t corrupt = 0;
	const auto read = [&](const void *at, void *out, size_t n) {
		const auto addr = reinterpret_cast<uintptr_t>(at);
		const auto copy = [&](const auto &bytes) {
			if (n != sizeof(bytes)) return false;
			memcpy(out, bytes, n);
			if (addr == corrupt) static_cast<uint8_t *>(out)[n - 1] ^= 1;
			return true;
		};
		const uint8_t list[] = {0xE8, 0xE2, 0x6C, 0x01, 0x00, 0xE8, 0x0D, 0x4F, 0x01, 0x00};
		const uint8_t script[] = {0xE8, 0xF0, 0xDB, 0x0D, 0x00, 0x6A, 0x00, 0xE8, 0x29, 0xAC, 0xF8, 0xFF};
		const uint8_t opcode[] = {0x8B, 0x03};
		const uint8_t generic[] = {0x68, 0x28, 0xC5, 0xD8, 0x04, 0xE8, 0x26, 0x18, 0x01, 0x00};
		const uint8_t object[] = {0x68, 0x28, 0xC5, 0xD8, 0x04, 0xE8, 0x76, 0x0F, 0x01, 0x00};
		if (addr == kIdleConstructRenderCall) return copy(list);
		if (addr == kScriptLoadAllModels) return copy(script);
		if (addr == base + 0xEC528) return copy(opcode);
		if (addr == base + 0xA0250) return copy(generic);
		if (addr == base + 0xA0B00) return copy(object);
		return false;
	};
	constexpr uintptr_t end = base + 0x100000;
	if (!mc::sim::MatchesSectorHandoff(base, end, read) ||
	    mc::sim::MatchesSectorHandoff(base, base + 0xEC529, read)) return false;
	for (auto probe : {kIdleConstructRenderCall, kScriptLoadAllModels, base + 0xEC528, base + 0xA0250, base + 0xA0B00}) {
		corrupt = probe;
		if (mc::sim::MatchesSectorHandoff(base, end, read)) return false;
	}
	return true;
}

int issued = 0;
void __cdecl IssueModel(int id, int flags)
{
	if (mc::sim::g_sectorHandoff || flags || id != 13532) issued = -100;
	else ++issued;
}

void __cdecl WorldScan(void *)
{
	if (!mc::sim::g_sectorHandoff || !mc::sim::g_sectorHandoff->Hold(13532, 1, 0, IssueModel) || issued)
		issued = -100;
}

void __cdecl AdvanceChannel()
{
	++steps;
	if (pending > 0) --pending;
}
}

int main()
{
	using namespace mc::sim;
	if (!CheckSectorSites()) return 7;
	RunVehicleIdle(WorldScan, nullptr, IssueModel);
	if (g_sectorHandoff || issued != 1) return 8;
	auto &stream = g_guards[12];
	if (stream.site != kCallStreamingUpdate) return 2;
	stream.origTarget = reinterpret_cast<uintptr_t>(&FullUpdate);
	const auto dispatch = reinterpret_cast<VoidFn>(stream.hookFn);
	g_lastRenderSubmitHz = 20;
	g_lastTargetSimHz = 100;
	g_inSimOnlyTick = 1;
	uint8_t disabled = 0, scene = 0, draining = 0;
	g_streamStep = {AdvanceChannel, &pending, &disabled, &scene, &draining, true};
	pending = 7;
	for (int i = 0; i < 4; ++i) dispatch();
	printf("20/100 Hz: channel steps=%d full=%d pending=%d\n", steps, full, pending);
	if (steps != 4 || full || pending != 3) return 1;
	for (uint8_t *flag : {&disabled, &scene, &draining}) {
		*flag = 1;
		dispatch();
		*flag = 0;
	}
	g_streamStep.driving = false;
	dispatch();
	g_streamStep.driving = true;
	pending = 0;
	dispatch();
	pending = 1;
	g_streamStep = {};
	dispatch();
	mc::EnvInfo env{};
	env.isGta10US = env.hasArizona = true;
	uintptr_t mismatch = 0;
	const auto check = [&](uintptr_t orig) {
		return MatchesStreamingStep(env, orig, [&](uintptr_t at, const auto &) { return at != mismatch; });
	};
	using namespace mc::gta;
	if (!check(kStreamingUpdate) || check(kStreamingUpdate + 1)) return 3;
	for (auto site : {kStreamingUpdate, kLoadRequestedCall, kLoadRequestedModels, kRequestedModelsBody}) {
		mismatch = site;
		if (check(kStreamingUpdate)) return 4;
	}
	mismatch = 0;
	env.hasArizona = false;
	if (check(kStreamingUpdate)) return 5;
	env.hasArizona = env.hasAmazing = true;
	if (check(kStreamingUpdate)) return 6;
	g_inSimOnlyTick = 0;
	dispatch();
	return full == 1 && steps == 4 ? 0 : 1;
}
