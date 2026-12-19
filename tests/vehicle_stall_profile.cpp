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
#include "core/debug_cpu_profiler.h"
#include "core/scene_profile.h"
#include "core/sim_tick_diagnostics.h"
#include "core/debug_session_extra.cpp"
#include "gfx/d3d11_presenter.h"
#include <memory>
#include <wrl/client.h>

static bool CheckSurfaceTiming()
{
	using Microsoft::WRL::ComPtr;
	ComPtr<ID3D11Device> dev;
	ComPtr<ID3D11DeviceContext> ctx;
	if (FAILED(D3D11CreateDevice(nullptr, D3D_DRIVER_TYPE_WARP, nullptr, 0, nullptr, 0,
	                            D3D11_SDK_VERSION, &dev, nullptr, &ctx))) return false;
	constexpr UINT side = 512u;
	std::vector<uint32_t> pixels(side * side, 0xffc45031u);
	std::vector<uint32_t> result(side * side);
	const D3D11_SUBRESOURCE_DATA data{pixels.data(), side * 4u, 0};
	const D3D11_TEXTURE2D_DESC desc{side, side, 1, 1, DXGI_FORMAT_B8G8R8A8_UNORM, {1, 0},
	                               D3D11_USAGE_DEFAULT, D3D11_BIND_RENDER_TARGET, 0, 0};
	ComPtr<ID3D11Texture2D> tex;
	if (FAILED(dev->CreateTexture2D(&desc, &data, &tex))) return false;
	auto presenter = std::make_unique<mc::gfx::D3D11Presenter>();
	mc::ReadbackTimes t{};
	for (int i = 0; i < 2; ++i) {
		result[0] = 0;
		if (!presenter->ExecuteReadbackNow(dev.Get(), ctx.Get(), tex.Get(), 0, side, side,
		                                   reinterpret_cast<uint8_t *>(result.data()), side * 4u, i ? &t : nullptr) ||
		    result != pixels) return false;
	}
	return t.beforeCopy > 0 && t.beforeCopy <= t.mapBegin && t.mapBegin <= t.mapEnd;
}

int main()
{
	using namespace mc;
	DebugSessionExtraReset(false);
	g_debugSessionActive.store(true);
	DebugSimCpuSample frame{};
	frame.frameId = 26649;
	frame.vehicleStepCm = 127.2f;
	frame.workMs = 6.0f;
	frame.paceMs = 4.0f;
	DebugSessionRecordSimCpu(frame);
	frame.frameId = 26650;
	frame.frameSeq = 43001;
	frame.cameraMode = 18;
	frame.vehicleStepCm = 800.9f;
	frame.sceneBeginQpc = 200;
	frame.sceneEndQpc = 400;
	frame.paceMs = 4.33f;
	frame.workMs = 381.57f;
	frame.sceneMs = 378.87f;
	FrameReadbacks reads{};
	reads.Record(frame.frameId, 10, 110, {30, 35, 95});
	reads.Record(frame.frameId, 120, 180, {130, 140, 160});
	frame.readbacks = reads.Sample(frame.frameId, 0.1);
	DebugSessionRecordSimCpu(frame);
	frame.frameId += 2;
	frame.frameSeq += 2;
	frame.readbacks = reads.Sample(frame.frameId, 0.1);
	DebugSessionRecordSimCpu(frame);
	g_debugSessionActive.store(false);
	std::string out;
	DebugSessionExtraAppendReport(out);
	if (out.find("f=26650 work=381.57") == std::string::npos) return 2;
	if (out.find("sceneSamples=") == std::string::npos) {
		puts("FAIL #121520 scene timing has no matching stack sample coverage");
		return 1;
	}
	if (out.find("seq=43001 mode=18 vehicleStepCm=800.9 prevCm=127.2 prevTickMs=10.00") == std::string::npos ||
	    out.find("seq=43003 mode=18 vehicleStepCm=800.9 prevCm=-1.0") == std::string::npos) return 3;
	if (out.find("rbCount=0 rbMs=0.00 rbBeforeCopyMs=0.00 rbMapMs=0.00") == std::string::npos) {
		puts("FAIL: scene samples cannot distinguish render queue delays from surface Map waits");
		return 4;
	}
	if (out.find("rbCount=2 rbMs=16.00 rbBeforeCopyMs=3.00 rbMapMs=8.00 rbWorstMs=10.00") == std::string::npos)
		return 11;
	reads.Record(frame.frameId, 10, 30, {});
	const auto failed = reads.Sample(frame.frameId, 0.1);
	if (failed.count != 1 || failed.totalMs != 2.f || failed.beforeCopyMs || failed.mapMs) return 12;
	if (!CheckSurfaceTiming()) return 13;
	const std::vector<ProfSample> samples{
		{199, {1, 2, 3}, 3}, {200, {4, 5, 6}, 3}, {231, {4, 5}, 2},
		{300, {4, 5, 7}, 3}, {399, {4, 5, 6}, 3}, {400, {4, 5, 7}, 3},
	};
	const auto spike = ProfileScene(samples, 200, 400);
	if (spike.total != 4 || spike.matching != 2 || !spike.stack ||
	    spike.stack->depth != 3 || spike.stack->frames[2] != 6) return 4;
	if (ProfileScene(samples, 400, 401).total != 1 || ProfileScene(samples, 0, 400).stack ||
	    ProfileScene(samples, 500, 400).stack || ProfileScene({}, 1, 2).total) return 5;
	DebugSessionExtraReset(false);
	g_debugSessionActive.store(true);
	DiagCounters dg{};
	SimTickWindow window{};
	window.Advance(dg, 1000000, 1000000, true);
	const auto gap = window.Advance(dg, 1639500, 1000000, true);
	frame.frameId = 26584;
	frame.workMs = gap.gapMs - frame.paceMs;
	frame.longGap = gap.longGap;
	LARGE_INTEGER freq{};
	QueryPerformanceFrequency(&freq);
	frame.sceneBeginQpc = g_extraOrigin.QuadPart + freq.QuadPart;
	frame.sceneEndQpc = frame.sceneBeginQpc + 100;
	if (gap.ShouldProfile(true)) DebugSessionRecordSimCpu(frame);
	const auto away = window.Advance(dg, 2639500, 1000000, false);
	const auto back = window.Advance(dg, 3639500, 1000000, true);
	if (away.ShouldProfile(false) || back.ShouldProfile(true) || gap.active) return 7;
	g_debugSessionActive.store(false);
	out.clear();
	DebugSessionExtraAppendReport(out);
	if (g_simCpu.n || g_simCpu.topCnt != 1 || out.find("gap=1 sceneStartMs=1000.00") == std::string::npos ||
	    out.find("f=26584 work=635.17") == std::string::npos) {
		puts("FAIL #121520 focused 639.5ms freeze absent from top ticks or included in routine averages");
		return 6;
	}
	if (out.find("[MC_STREAM frame=26584 ") != std::string::npos) return 14;
	std::vector<ProfSample> ioSamples = samples;
	for (auto &s : ioSamples) {
		s.readQpc = s.qpc + 1;
		s.readOps = s.qpc;
		s.readBytes = 5000000000ULL + 2 * s.qpc;
	}
	const auto io = ProfileScene(ioSamples, 200, 400);
	if (io.readSpan != 100 || io.readOps != 100 || io.readBytes != 200 ||
	    ProfileScene(ioSamples, 300, 400).readSpan != 0) return 16;
	DebugSessionExtraReset(true);
	g_debugSessionActive.store(true);
	g_tickTimers.sectors.checked = 3;
	g_tickTimers.sectors.blocked = 1;
	g_tickTimers.sectors.Request(41, 1, 1);
	g_tickTimers.sectors.Request(42, 1, 4);
	frame.activity = g_tickTimers.Take(freq.QuadPart);
	if (g_tickTimers.Take(freq.QuadPart).sectors.firstModel != -1) return 17;
	DebugSessionRecordSimCpu(frame);
	g_debugSessionActive.store(false);
	out.clear();
	DebugSessionExtraAppendReport(out);
	if (out.find("[MC_STREAM frame=26584 checked=3 occludedHeld=1 requests=2 queuedDelta=3 "
	             "peakAfterRequest=4 firstModel=42 sceneReadSpanMs=0.000 procReadOps=-1 procReadBytes=-1]") == std::string::npos) {
		puts("FAIL #173736 manual freeze report lacks sector requests and sampled process reads");
		return 15;
	}
	puts("PASS #121520 scene window, distinct callers, missing history, focused gap and vehicle step");
	return 0;
}
