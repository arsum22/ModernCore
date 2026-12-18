// From an x86 MSVC Native Tools prompt, run
// cl /std:c++20 /EHsc /O2 /W4 /WX /Isrc tests\vehicle_camera.cpp && vehicle_camera.exe
#ifdef NDEBUG
#error This test requires assertions
#endif
#include "input/camera_1000hz.h"

#include <cassert>
#include <cstdio>

static int CheckHandoff()
{
	using namespace mc::input;
	int failures = 0;
	auto check = [&](bool ok, const char *name) {
		if (!ok) { ++failures; std::printf("FAIL %s\n", name); }
	};
	WorldHandoff h{};
	h.Update(-0.35f, 69300, 5400, 1000000);
	check(h.EntityU() == -1.0f && h.u == 0.0f, "single stall clears motion history");
	// Report 67580, frames 43174-43176. The first recovery tick has no saved entity delta.
	h.Update(0.14f, 25200, 5400, 1000000);
	check(h.EntityU() == 0.0f && h.u == 0.0f, "do not reuse discarded carry for labels");
	constexpr int16_t modes[] = {3, 18, 22};
	for (auto mode : modes) {
		const float start[] = {10.0f, 5.0f, 0.0f}, end[] = {14.0f, 5.0f, 0.0f};
		float target[3]{};
		InterpolateCameraTarget(mode, start, end, h.TargetU(mode, 0.14f), target);
		check(target[0] == end[0], "camera stays on the vehicle after clearing carry");
	}
	check(h.TargetU(4, 0.14f) == 0.14f && h.TargetU(53, -0.2f) == -0.2f, "aim handoff unchanged");
	h.Update(0.06f, 22900, 5400, 1000000);
	check(h.EntityU() == 0.06f && h.TargetU(18, 0.06f) == 0.06f, "resume on fresh motion");
	h.Update(0.2f, 40000, 10800, 1000000);
	check(h.EntityU() == 0.2f, "40 ms threshold");
	h.Update(0.1f, 50000, 54000, 1000000);
	check(h.EntityU() == 0.1f, "20 Hz is on time");
	h.Update(-0.1f, 10500, 10800, 1000000);
	check(h.EntityU() == 0.0f, "late tick without history reset");
	h.Update(0.99f, 1000, 10800, 1000000);
	check(h.EntityU() == 0.98f, "early tick carry cap");
	return failures;
}

int main()
{
	using namespace mc::input;
	const float prev[3] = {100.0f, 20.0f, 5.0f};
	const float curr[3] = {101.0f, 18.0f, 5.5f};
	const float next[3] = {102.0f, 16.0f, 6.0f};
	const float late = 1.0f - MapSmoothAlpha(2.0f);
	float target[3]{};
	constexpr int16_t vehicleModes[] = {3, 18, 22};
	for (int16_t mode : vehicleModes) {
		InterpolateCameraTarget(mode, prev, curr, 0.5f, target);
		assert(target[0] == 100.5f && target[1] == 19.0f && target[2] == 5.25f);

		// On a delayed tick the vehicle is still at curr. The next tick must start there too.
		float handoff[3]{};
		InterpolateCameraTarget(mode, prev, curr, late, handoff);
		InterpolateCameraTarget(mode, handoff, next, 1.0f, target);
		for (int axis = 0; axis < 3; ++axis) assert(target[axis] == curr[axis]);
	}

	InterpolateCameraTarget(4, prev, curr, late, target);
	assert(target[0] > curr[0] && target[1] < curr[1]);
	return CheckHandoff();
}
