// Copyright (c) 2026 Softik Inquisitor (https://t.me/softik_inquisitor). SPDX-License-Identifier: CC-BY-NC-SA-4.0 (see LICENSE).
#include "retained/im3d_shadow_motion.cpp"
#include <cstdio>

namespace mc {
Config g_cfg{};
uint32_t GetMaxFps() { return 240u; }
bool SafeReadBytes(const void *, void *, size_t) { return false; }
}

namespace mc::retained {
static unsigned tracked = 0;
ParticleMotionTracker &ParticleMotionTracker::Instance() { static ParticleMotionTracker p; return p; }
uint32_t ParticleMotionTracker::TrackQuad(uint64_t, float, float, float, float) { return ++tracked; }
MotionTracker::MotionTracker() = default;
MotionTracker &MotionTracker::Instance() { static MotionTracker mt; return mt; }
uint32_t MotionTracker::TrackEntity(const void *, uint64_t) { return 0; }
uint32_t MotionTracker::FindNearestVehicleMotionId(float, float, float, float) const { return 0; }
uint32_t MotionTracker::FindNearestVehicleMotionIdByVelocity(float, float, float, float, float, float, float) const { return 0; }
uint32_t MotionTracker::FindNearestMovingMotionIdByVelocity(float, float, float, float, float, float, float) const { return 0; }
bool MotionTracker::GetDeltaNegPos(uint32_t, float[3]) const { return false; }
} // namespace mc::retained

int main()
{
	using namespace mc::retained;
	using mc::gfx::WorldIm3DVertex;
	int failures = 0;
	auto check = [&](bool ok, const char *name) {
		if (!ok) { ++failures; std::printf("FAIL %s\n", name); }
	};
	constexpr float corners[4][2] = { {0, 0}, {1, 0}, {1, 1}, {0, 1} };
	auto point = [&](int i) {
		WorldIm3DVertex v{};
		v.posW[0] = corners[i][0];
		v.posW[1] = corners[i][1];
		return v;
	};
	auto testIndexed = [&](const uint16_t (&indices)[6], bool valid, const char *label) {
		WorldIm3DVertex v[] = { point(0), point(1), point(2), point(3) };
		tracked = 0;
		ApplyVerifiedQuadParticleMotion(v, 4, indices, 6, 1);
		const unsigned expected = valid ? 1u : 0u;
		check(tracked == expected && v[0].motionId == expected && v[1].motionId == expected &&
		      v[2].motionId == expected && v[3].motionId == expected, label);
	};
	testIndexed({ 0, 1, 2, 0, 2, 3 }, true, "indexed quad");
	testIndexed({ 0, 1, 3, 3, 2, 1 }, true, "indexed alternate diagonal");
	testIndexed({ 0, 1, 2, 0, 1, 2 }, false, "duplicate triangle does not move an unused fourth vertex");
	testIndexed({ 0, 1, 2, 3, 3, 2 }, false, "degenerate second triangle");
	testIndexed({ 0, 0, 2, 1, 2, 3 }, false, "degenerate first triangle");
	testIndexed({ 0, 1, 2, 2, 3, 4 }, false, "out-of-group index");

	WorldIm3DVertex batch[18]{};
	constexpr unsigned order[6] = { 0, 1, 2, 2, 3, 0 };
	for (unsigned i = 0; i < 18; ++i) batch[i] = point(order[i % 6]);
	// Two unrelated triangles between valid quads must not consume a history slot.
	for (unsigned i = 9; i < 12; ++i) batch[i].posW[2] += 0.5f;
	tracked = 0;
	check(ApplyUnindexedQuadParticleMotion(batch, 18, 1), "recognized mixed effect list");
	check(tracked == 2, "exactly two valid particles");
	bool stamped = true;
	for (unsigned i = 0; i < 18; ++i)
		stamped &= batch[i].motionId == (i < 6 ? 1u : i < 12 ? 0u : 2u);
	check(stamped, "a good first pair does not validate a disconnected second pair");

	WorldIm3DVertex repeated[] = { point(0), point(1), point(2), point(2), point(1), point(0) };
	tracked = 0;
	check(!ApplyUnindexedQuadParticleMotion(repeated, 6, 1) && tracked == 0, "reversed duplicate has no fourth corner");
	WorldIm3DVertex tiny[6]{};
	for (unsigned i = 0; i < 6; ++i) {
		tiny[i] = point(order[i]);
		tiny[i].posW[0] *= 0.005f;
		tiny[i].posW[1] *= 0.005f;
	}
	tracked = 0;
	check(ApplyUnindexedQuadParticleMotion(tiny, 6, 1) && tracked == 1, "sub-centimetre quad keeps its four corners");
	tiny[4] = tiny[5];
	tracked = 0;
	check(!ApplyUnindexedQuadParticleMotion(tiny, 6, 1) && tracked == 0, "collapsed second edge");
	std::printf("Particle topology: %d failures\n", failures);
	return failures != 0;
}
