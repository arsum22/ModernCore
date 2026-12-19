// Copyright (c) 2026 Softik Inquisitor (https://t.me/softik_inquisitor). SPDX-License-Identifier: CC-BY-NC-SA-4.0 (see LICENSE).
#include <cstdio>
#include <d3d9.h>
#include <d3d11.h>
#include <vector>
#pragma comment(lib, "user32.lib")

// Inspect the CPU history without creating a swap chain or depending on the desktop cursor.
#define private public
#include "gfx/world2d_reproj.h"
#undef private
#include "gfx/d3d11_device9.h"
#include "retained/motion_tracker.h"
#include "retained/local_live_pose.h"

namespace mc::gfx {
class AnchorRecorder {
public:
	uint32_t count = 0;
	World2DAnchor first{};
	void SubmitWorld2DAnchors(const D3DMATRIX &, const D3DMATRIX &, uint32_t, uint32_t,
	                          const World2DAnchor *anchors, uint32_t n)
	{
		count = n;
		if (n) first = anchors[0];
	}
};
}

#define ProxyD3D11Device9 AnchorRecorder
#include "retained/world2d_anchors.cpp"
#undef ProxyD3D11Device9
#include "gfx/world2d_reproj.cpp"

namespace mc {
Config g_cfg{};
std::atomic<bool> g_debugSessionActive{false};
bool IsRenderDumpActive() { return false; }
void DebugDumpLine(const char *, ...) {}
void DebugSessionRecordW2dEvent(uint8_t, bool, bool, float, float, float, float, uint32_t, uint32_t, uint32_t) {}
bool gfx::D3D11Executor::IsRhwPosAtZero(const D11VertexDecl9 *, DWORD) { return false; }
input::Camera1000Hz &input::Camera1000Hz::Instance() { static Camera1000Hz camera; return camera; }
uint32_t GetMaxFps() { return 0; }
bool IsGta10US() { return false; }
bool PatchTrampoline(uintptr_t, size_t, const uint8_t *, void *, void **) { return false; }
void LogInfo(const char *, ...) {}
}

namespace mc::retained {
bool HasLocalLivePose() { return false; }
bool EvalLocalVehLiveDeltaForPoint(uint32_t, const float *, int64_t, float *) { return false; }
bool EvalLocalPedLiveDeltaForPoint(uint32_t, uint32_t, const float *, int64_t, float *) { return false; }
MotionTracker::MotionTracker() = default;
MotionTracker &MotionTracker::Instance() { static MotionTracker mt; return mt; }
bool MotionTracker::GetDeltaNegPos(uint32_t id, float out[3]) const { out[0] = static_cast<float>(id); return true; }
uint32_t MotionTracker::FindNearestMovingMotionIdByVelocity(float, float, float, float, float, float, float) const { return 0; }
bool IsLocalVehicleMotionId(uint32_t) { return false; }
bool MatchLocalPedSimPoint(const float *, bool, const float *, uint8_t &) { return false; }
}

int main()
{
	int failures = 0;
	auto check = [&](bool ok, const char *name) {
		if (!ok) { ++failures; std::printf("FAIL %s\n", name); }
	};
	mc::g_cfg.cameraInterp = true;
	mc::g_cfg.simHz = 100;
	auto &collector = mc::retained::World2DAnchorCollector::Instance();
	collector.Install();
	mc::gfx::AnchorRecorder sink;
	D3DMATRIX identity{};
	identity._11 = identity._22 = identity._33 = identity._44 = 1.0f;
	auto submit = [&](uint32_t w = 1280) {
		sink.count = 0;
		collector.FinalizeAndSubmit(&sink, identity, identity, w, 720, 0.0f);
	};
	const float car[] = {0.25f, 0.25f, 3.0f};
	for (uint32_t tick = 1; tick <= 3; ++tick) {
		collector.RecordVehicleAnchor(car, 1.0f, 0);
		collector.RecordVehicleAnchor(car, 1.0f, tick);
		submit();
		check(sink.count == 1 && sink.first.negDeltaPos[0] == static_cast<float>(tick),
		      "deduplicate vehicle atomics only within the same frame");
	}
	for (uint32_t tick = 0; tick < 65536; ++tick) {
		collector.RecordVehicleAnchor(car, 1.0f, 7);
		submit();
		if (sink.count != 1 || sink.first.negDeltaPos[0] != 7.0f) {
			check(false, "vehicle survives grid generation wrap");
			break;
		}
	}
	auto label = [&](uint32_t width = 1280) {
		collector.RecordCalcScreenAnchor(0.0f, 0.0f, 5.0f, 200.0f, 150.0f, 5.0f);
		submit(width);
		check(sink.count == 1, "visible label submitted");
		return (sink.first.flags & 0x10u) != 0u;
	};
	check(!label() && label(), "preserve history between consecutive frames");
	collector.ResetFrame();
	check(!label(), "discard label history across a disabled frame");
	check(!label(1920), "discard screen positions across a viewport resize");
	collector.Shutdown();

	static mc::gfx::World2DReproj render;
	render.m_active = render.m_hasPrevFrame = true;
	render.m_prevClusters.emplace_back();
	render.m_currClusters.emplace_back();
	render.m_matchedRects.emplace_back();
	render.ClearFrame();
	check(!render.m_hasPrevFrame && render.m_prevClusters.empty() && render.m_currClusters.empty() &&
	      render.m_matchedRects.empty(), "discard old HUD classifications and parent bars across a gap");
	// A rounded cap is outside the viewport but shares an edge with a visible HP bar.
	render.m_active = render.m_hasCalcScreenAnchors = true;
	render.m_vpW = 1920;
	render.m_vpH = 1080;
	render.m_anchorCount = 1;
	render.m_anchors[1].flags = mc::gfx::kW2DKindCalcScreen;
	render.m_anchors[1].screenPos[0] = 50.0f;
	render.m_anchors[1].screenPos[1] = 300.0f;
	const float bar[][4] = {
		{-9, 304, 0, 1}, {-2, 300, 0, 1}, {-2, 308, 0, 1}, {102, 300, 0, 1}, {102, 308, 0, 1},
	};
	const uint16_t indices[] = {0, 1, 2, 1, 2, 3, 2, 3, 4};
	// With no tag VB, TryUploadTags returns before touching the context.
	auto *ctx = reinterpret_cast<ID3D11DeviceContext *>(&render);
	uint32_t base = 0;
	render.TagIndexedDraw(ctx, reinterpret_cast<const uint8_t *>(bar), sizeof(bar), sizeof(bar[0]),
	                      reinterpret_cast<const uint8_t *>(indices), sizeof(indices), DXGI_FORMAT_R16_UINT,
	                      D3DPT_TRIANGLELIST, 3, 0, 0, 5, 0, true, identity, 0, 0, 1920, 1080, false, {}, base);
	check(render.m_scratchTags == std::vector<uint16_t>({1, 1, 1, 1, 1}), "indexed HP cap must move with the bar");
	render.TagNonIndexedDraw(ctx, reinterpret_cast<const uint8_t *>(bar), sizeof(bar), sizeof(bar[0]),
	                         D3DPT_TRIANGLESTRIP, 3, 0, true, identity, 0, 0, 1920, 1080, false, {}, base);
	check(render.m_scratchTags == std::vector<uint16_t>({1, 1, 1, 1, 1}), "strip HP cap must move with the bar");
	const auto oldHistory = render.m_currClusters.size();
	render.m_anchors[1].screenPos[0] = 0.0f;
	check(!render.TagNonIndexedDraw(ctx, reinterpret_cast<const uint8_t *>(bar), sizeof(bar), sizeof(bar[0]),
	                               D3DPT_TRIANGLELIST, 1, 0, true, identity, 0, 0, 1920, 1080, false, {}, base) &&
	      render.m_currClusters.size() == oldHistory, "fully offscreen UI must stay out of anchor history");
	float mirrored[5][4]{};
	for (unsigned i = 0; i < 5; ++i) {
		mirrored[i][0] = 1920.0f - bar[i][0];
		mirrored[i][1] = 500.0f + bar[i][1];
		mirrored[i][3] = 1.0f;
	}
	render.m_anchors[1].screenPos[0] = 1870.0f;
	render.m_anchors[1].screenPos[1] = 800.0f;
	render.m_scratchTags.clear();
	render.TagNonIndexedDraw(ctx, reinterpret_cast<const uint8_t *>(mirrored), sizeof(mirrored), sizeof(mirrored[0]),
	                         D3DPT_TRIANGLESTRIP, 3, 0, true, identity, 0, 0, 1920, 1080, false, {}, base);
	check(render.m_scratchTags == std::vector<uint16_t>({1, 1, 1, 1, 1}), "right edge HP cap must stay attached");
	return failures;
}
