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

void __cdecl AdvanceChannel()
{
	++steps;
	if (pending > 0) --pending;
}
}

int main()
{
	using namespace mc::sim;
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
