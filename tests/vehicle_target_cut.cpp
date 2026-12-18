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
};
template<auto TrackFrame, auto Local, auto FrameId, auto Limit>
struct Access {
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
                       &MotionTracker::m_curFrameId, &MotionTracker::m_frameMaxDistSq>;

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
}

int main()
{
	int failures = 0;
	failures += Check(18.8f, 12.0f, false, true);
	failures += Check(18.8f, 25.325f, false, false);
	failures += Check(12.0f, 12.0f, false, false);
	failures += Check(4.0f, 12.0f, true, true);
	failures += Check(1.86f, 12.0f, false, false);
	std::printf("Vehicle target cuts: %d failures\n", failures);
	return failures != 0;
}
