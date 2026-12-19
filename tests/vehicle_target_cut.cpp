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
#include "input/camera_1000hz.h"
#include "retained/motion_tracker.h"
#include <cstdio>
#include <cmath>

namespace {
using mc::retained::MotionTracker;
using mc::rw::RwFrame;

struct Fixture {
	friend uint32_t Track(Fixture, MotionTracker &, RwFrame &, uint64_t, float);
	friend void StartFrame(Fixture, MotionTracker &, uint64_t);
};
template<auto TrackFrame, auto Local, auto FrameId, auto Limit, auto BeginFrame>
struct Access {
	friend void StartFrame(Fixture, MotionTracker &tracker, uint64_t frame) { (tracker.*BeginFrame)(frame); }
	friend uint32_t Track(Fixture, MotionTracker &tracker, RwFrame &root, uint64_t frame, float limit)
	{
		tracker.*Local = &root;
		tracker.*FrameId = frame;
		tracker.*Limit = limit * limit;
		float pad{};
		return (tracker.*TrackFrame)(&root, frame, pad, 0, &root.ltm, true);
	}
};
template struct Access<&MotionTracker::TrackFrame, &MotionTracker::m_localVehRoot,
                       &MotionTracker::m_curFrameId, &MotionTracker::m_frameMaxDistSq,
                       &MotionTracker::BeginFrameIfNeeded>;

int Check(float displacement, float limit, bool spin, bool expectCut)
{
	auto &tracker = MotionTracker::Instance();
	tracker.ResetAll();
	RwFrame root{};
	root.root = &root;
	root.ltm.right.x = root.ltm.up.y = root.ltm.at.z = 1.0f;
	Track(Fixture{}, tracker, root, 71u, limit);
	root.ltm.pos.x = displacement;
	if (spin) root.ltm.right.x = root.ltm.up.y = -1.0f;
	const uint32_t id = Track(Fixture{}, tracker, root, 72u, limit);
	float shift[3]{};
	if (!tracker.GetDeltaNegPos(id, shift) || shift[0] != (expectCut ? 0.0f : -displacement)) return 1;
	const float start[3]{}, end[3]{displacement, 0, 0};
	// A 101.3 ms publish interval allows 25.325 m of camera travel, even if capture rejected the root.
	constexpr int16_t modes[]{3, 18, 22};
	for (const auto mode : modes) {
		const auto *cut = tracker.SnappedLocalVehicle(72u);
		if (tracker.SnappedLocalVehicle(71u) || tracker.SnappedLocalVehicle(73u)) return 1;
		if (mc::input::ShouldSnapCameraPosition(0, 101.3f, 4, &root, cut) ||
		    mc::input::ShouldSnapCameraPosition(0, 101.3f, 53, &root, cut) ||
		    mc::input::ShouldSnapCameraPosition(0, 101.3f, mode, &root.ltm, cut) ||
		    !mc::input::ShouldSnapCameraPosition(26.0f * 26.0f, 101.3f, mode, nullptr, nullptr)) return 1;
		const bool snapped = mc::input::ShouldSnapCameraPosition(displacement * displacement, 101.3f, mode, &root, cut);
		if (!expectCut && snapped) return 1;
		for (int i = 0; i <= 100; ++i) {
			const float u = snapped ? 0.0f : (1.0f - i * 0.01f);
			float target[3]{};
			mc::input::InterpolateCameraTarget(mode, start, end, u, target);
			const float car = displacement + shift[0] * u;
			if (std::fabs(car - target[0]) > 0.0001f || (!expectCut && i == 0 && car != 0.0f)) {
				std::printf("FAIL mode=%d spin=%d limit=%.1f car=%.2f target=%.2f\n", mode, spin, limit, car, target[0]);
				return 1;
			}
		}
	}
	return 0;
}

int CheckRecoveryHandoff()
{
	using namespace mc::input;
	auto &tracker = MotionTracker::Instance();
	tracker.ResetAll();
	RwFrame root{};
	root.root = &root;
	root.ltm.right.x = root.ltm.up.y = root.ltm.at.z = 1.0f;
	Track(Fixture{}, tracker, root, 81340, 12.0f);

	// Report 150736: 2.351 m during the slow tick. The last Replay rendered only 41.9%.
	constexpr float travel = 2.351f, previousU = 1.0f - 0.419f;
	const float before[]{0.0f, 0.0f, 0.0f}, stalled[]{travel, 0.0f, 0.0f};
	StartFrame(Fixture{}, tracker, 81341);
	root.ltm.pos.x = travel;
	const uint32_t stalledId = Track(Fixture{}, tracker, root, 81341, 12.0f);
	WorldHandoff handoff{};
	handoff.Update(0.22f, 65160, 10800, 1000000);
	tracker.PatchHandoffUPrev(nullptr, handoff.u);
	float shift[3]{}, previousCamera[3]{};
	if (!tracker.GetDeltaNegPos(stalledId, shift) || std::fabs(shift[0] + travel) > 0.0001f)
		return 1;
	const float previousVehicle = travel + shift[0] * previousU;
	InterpolateCameraTarget(18, before, stalled, previousU, previousCamera);

	StartFrame(Fixture{}, tracker, 81342);
	root.ltm.pos.x = travel + 0.38f;
	const uint32_t recoveredId = Track(Fixture{}, tracker, root, 81342, 12.0f);
	handoff.Update(previousU, 10200, 10800, 1000000);
	tracker.PatchHandoffUPrev(nullptr, handoff.u);
	if (!tracker.GetDeltaNegPos(recoveredId, shift)) return 1;
	float recoveredCamera[3]{};
	InterpolateCameraTarget(18, before, stalled, handoff.TargetU(18, previousU), recoveredCamera);
	const float recoveredVehicle = root.ltm.pos.x + shift[0];
	if (std::fabs(previousVehicle - recoveredVehicle) > 0.001f ||
	    std::fabs(previousCamera[0] - recoveredCamera[0]) > 0.001f ||
	    std::fabs(recoveredCamera[0] - recoveredVehicle) > 0.001f) {
		std::printf("FAIL report 150736: camera jumps %.3f m, vehicle jumps %.3f m across recovery\n",
		            recoveredCamera[0] - previousCamera[0], recoveredVehicle - previousVehicle);
		return 1;
	}

	// A missing capture must never contribute an earlier pose to this handoff.
	StartFrame(Fixture{}, tracker, 81344);
	root.ltm.pos.x += 1.0f;
	const uint32_t afterMissing = Track(Fixture{}, tracker, root, 81344, 12.0f);
	tracker.PatchHandoffUPrev(nullptr, handoff.u);
	if (tracker.GetDeltaNegPos(afterMissing, shift) && shift[0] != 0.0f) {
		std::printf("FAIL missing capture: vehicle reuses %.3f m of stale motion\n", -shift[0]);
		return 1;
	}
	return 0;
}

}

int main()
{
	int failures = CheckRecoveryHandoff();
	failures += Check(18.8f, 12.0f, false, true);
	failures += Check(18.8f, 25.325f, false, false);
	failures += Check(12.0f, 12.0f, false, false);
	failures += Check(4.0f, 12.0f, true, true);
	failures += Check(1.86f, 12.0f, false, false);
	std::printf("Vehicle target cuts: %d failures\n", failures);
	return failures != 0;
}
