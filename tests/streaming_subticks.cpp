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
	constexpr uintptr_t client = 0x12000000u, hook = client + 0x150400u, saved = client + 0x40EB34u;
	bool wrapped = false;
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
		if (wrapped) {
			uint8_t call[sizeof(list)]{};
			memcpy(call, list, sizeof(list));
			const uint32_t rel = hook - kIdleConstructRenderCall - 5;
			memcpy(call + 1, &rel, 4);
			const uint8_t wrapper[] = {
				0xA0, 0x2C, 0xEB, 0x40, 0x12, 0xC6, 0x05, 0x2C, 0xEB, 0x40, 0x12, 0x00, 0x56, 0x8B, 0x35,
				0x34, 0xEB, 0x40, 0x12, 0x84, 0xC0, 0x74, 0x05, 0xE8, 0x94, 0x57, 0x00, 0x00, 0xFF, 0xD6, 0x5E, 0xC3};
			const uint8_t original[] = {0xE0, 0x56, 0x55, 0x00};
			if (addr == kIdleConstructRenderCall) return copy(call);
			if (addr == hook) return copy(wrapper);
			if (addr == saved) return copy(original);
		}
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
	wrapped = true;
	corrupt = 0;
	constexpr uintptr_t clientEnd = client + 0xFC0000;
	if (!mc::sim::MatchesSectorHandoff(base, end, read, client, clientEnd) ||
	    mc::sim::MatchesSectorHandoff(base, end, read) ||
	    mc::sim::MatchesSectorHandoff(base, end, read, client, saved + 3)) return false;
	for (auto site : {hook, saved, kIdleConstructRenderCall, kScriptLoadAllModels, base + 0xA0B00}) {
		corrupt = site;
		if (mc::sim::MatchesSectorHandoff(base, end, read, client, clientEnd)) return false;
	}
	return true;
}

bool CheckStreamingRedirect()
{
	mc::EnvInfo env{};
	env.isGta10US = env.hasArizona = env.hasFLA = true;
	using namespace mc::gta;
	uintptr_t corrupt = 0;
	const auto redirected = [&](uintptr_t site, const auto &bytes) {
		if (site == corrupt) return false;
		return site != kStreamingUpdate || (sizeof(bytes) == 1 && bytes[0] == 0xE9);
	};
	if (!mc::sim::MatchesStreamingStep(env, kStreamingUpdate, redirected)) return false;
	for (auto site : {kStreamingUpdate, kStreamingUpdate + 5u, kLoadAllCountRead,
	                  kLoadRequestedCall, kLoadRequestedModels, kRequestedModelsBody}) {
		corrupt = site;
		if (mc::sim::MatchesStreamingStep(env, kStreamingUpdate, redirected)) return false;
	}
	corrupt = 0;
	env.hasFLA = false;
	return !mc::sim::MatchesStreamingStep(env, kStreamingUpdate, redirected);
}

static int forwardedCalls = 0;
static int nativeCalls = 0;
void __cdecl NativeLoad() { ++nativeCalls; }
void __cdecl DelegatingClient()
{
	++forwardedCalls;
	mc::sim::InvokeStreamLoad(NativeLoad);
}

void __cdecl OtherClient() { ++forwardedCalls; }

bool CheckClientBinding()
{
	using namespace mc::sim;
	mc::EnvInfo env{};
	env.isGta10US = env.hasArizona = env.hasFLA = true;
	const uintptr_t callback = reinterpret_cast<uintptr_t>(&DelegatingClient);
	unsigned installations = 0;
	const auto layout = [](uintptr_t, const auto &) { return true; };
	const auto observe = [&] { ++installations; return true; };
	const bool native = MatchesStreamingStep(env, callback, layout);
	auto plan = PlanVehicleStream(env, callback, CheckSectorSites(), layout, observe);
	uint8_t disabled = 0, scene = 0, draining = 0;
	plan.disabled = &disabled;
	plan.scene = &scene;
	plan.draining = &draining;
	const bool batch = CanBatchVehicleRequests(plan, VehicleStreamingRate(100, 100));
	if (VehicleStreamingRate(0, 100) || VehicleStreamingRate(120, 100) || !VehicleStreamingRate(20, 100)) return false;
	printf("Arizona #181407: native=%d verifyDelegation=%d sector=%d regular100=%d\n",
	       native, plan.observe, plan.handoff, batch);
	if (native || !plan.observe || !batch || plan.CanAdvance() || installations != 1) return false;
	if (CanBatchVehicleRequests(plan, false)) return false;
	for (auto flag : {&disabled, &scene, &draining}) {
		*flag = 1;
		if (CanBatchVehicleRequests(plan, true)) return false;
		*flag = 0;
	}
	ForwardStreamUpdate(plan, OtherClient);
	if (plan.CanAdvance() || g_observedStreamLoad) return false;
	ForwardStreamUpdate(plan, DelegatingClient);
	if (!plan.CanAdvance() || g_observedStreamLoad) return false;
	ForwardStreamUpdate(plan, OtherClient);
	if (plan.CanAdvance() || forwardedCalls != 3 || nativeCalls != 1 || g_observedStreamLoad) return false;
	g_streamStep = plan;
	g_streamStep.forwarded = true;
	RunWorldIdle([](void *) {}, nullptr, false);
	if (g_streamStep.CanAdvance()) return false;
	g_streamStep = {};
	const auto badLoader = [](uintptr_t at, const auto &) { return at != mc::gta::kLoadRequestedCall; };
	const auto onlySector = PlanVehicleStream(env, callback, true, badLoader, observe);
	if (!onlySector.handoff || onlySector.advance || installations != 1) return false;
	const auto failed = PlanVehicleStream(env, callback, true, layout, [] { return false; });
	if (!failed.handoff || failed.advance || failed.observe) return false;
	const auto onlyStep = PlanVehicleStream(env, mc::gta::kStreamingUpdate, false, layout, observe);
	if (onlyStep.handoff || !onlyStep.CanAdvance() || onlyStep.observe || installations != 1) return false;
	env.hasAmazing = true;
	const auto other = PlanVehicleStream(env, callback, true, layout, observe);
	return !other.handoff && !other.advance && installations == 1;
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
	const bool sector = CheckSectorSites(), step = CheckStreamingRedirect();
	printf("Arizona #180513 FLA step=%d wrapped sector=%d\n", step, sector);
	if (!sector || !step) return 7;
	if (!CheckClientBinding()) return 9;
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
