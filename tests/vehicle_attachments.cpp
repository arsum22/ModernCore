// Copyright (c) 2026 Softik Inquisitor (https://t.me/softik_inquisitor). SPDX-License-Identifier: CC-BY-NC-SA-4.0 (see LICENSE).
#include <cstdio>
#include <vector>
#include "gfx/retained_gpu.h"
#include "retained/local_live_pose.h"

// Feed a pair of captured vehicle poses without hooking the game's render loop.
#define private public
#include "retained/motion_tracker.h"
#undef private
#include "retained/particle_motion.cpp"

namespace mc::retained {
MotionTracker::MotionTracker() = default;
MotionTracker &MotionTracker::Instance() { static MotionTracker mt; return mt; }
MotionTracker::Entry *MotionTracker::FindOrAlloc(uintptr_t) { return nullptr; }
uint32_t MotionTracker::TrackFrame(rw::RwFrame *, uint64_t, float &, int, const rw::RwMatrix *, bool) { return 0u; }
bool MotionTracker::GetDeltaNegPos(uint32_t id, float out[3]) const
{
	if (id == 0 || id >= m_deltas.size()) return false;
	memcpy(out, m_deltas[id].negDeltaPos, sizeof(float) * 3);
	return true;
}
uint32_t MotionTracker::AddTranslationMotion(uint64_t, const float *, const float delta[3])
{
	memcpy(m_deltas[2].negDeltaPos, delta, sizeof(float) * 3);
	return 2u;
}
}

int main()
{
	using namespace mc::retained;
	int failures = 0;
	auto check = [&](bool pass, const char *label) {
		if (!pass) { std::printf("FAIL %s\n", label); ++failures; }
	};
	auto &mt = MotionTracker::Instance();
	mt.m_deltas.resize(3);
	mc::rw::RwFrame root{};
	const float identity[4] = { 0, 0, 0, 1 };
	const float pos[3] = {}, prev[3] = { -0.12f, 0, 0 };
	mt.RecordVehSnap(&root, 1, pos, identity, true, prev, identity, true);
	mt.m_deltas[1].negDeltaPos[0] = prev[0];
	mt.m_deltas[1].backQuat[3] = 1;
	auto attach = [&](float dx) {
		const float a[3] = { 0, 2, 0 }, b[3] = { dx, 2, 0 };
		return mt.ResolveVehicleAttach(2, b, identity, true, a, identity);
	};
	check(attach(0.0f) == 0, "passing car must not move a stationary object");
	check(attach(-0.05f) == 0, "opposing ped accessory must not follow the car");
	check(attach(0.03f) == 0, "velocity fallback must not override a slower accessory");
	check(attach(0.12f) == 1, "rigid spoiler stays on the car");
	check(attach(0.10f) == 1, "small tracking error on moving accessory");
	auto &fx = ParticleMotionTracker::Instance();
	auto quad = [&](float dx, float sizeSq) {
		fx.ResetAll();
		fx.TrackQuad(1, 0, 2, 0, sizeSq);
		return fx.TrackQuad(2, dx, 2, 0, sizeSq);
	};
	check(quad(-0.05f, 0.5f) == 2 && fabsf(mt.m_deltas[2].negDeltaPos[0] - 0.05f) < 1e-6f,
	      "drifting smoke retains its own motion");
	check(quad(0.04f, 0.5f) == 2, "slow smoke cannot inherit triple its speed");
	check(quad(0.12f, 0.5f) == 1, "small attached light");
	check(quad(0.12f, 9.0f) == 1, "large neon strip");
	check(quad(0.0f, 0.5f) == 0, "stationary particle");
	check(fx.TrackQuad(4, 0, 20, 0, 0.5f) == 0, "frame gap clears smoke history");

	// A 90 degree turn takes a rigid point from (2,0) to (0,2) even at zero pivot speed.
	mt.m_vehSnapCnt = 0;
	const float turn[4] = { 0, 0, 0.70710678f, 0.70710678f };
	const float a[3] = { 2, 0, 0 }, b[3] = { 0, 2, 0 };
	mt.RecordVehSnap(&root, 1, pos, turn, true, pos, identity, false);
	check(mt.ResolveVehicleAttach(2, b, turn, true, a, identity) == 1, "turn around stationary pivot");
	std::printf("Vehicle attachments: %d failures\n", failures);
	return failures != 0;
}
