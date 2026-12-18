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
#include "retained/local_live_pose.cpp"
#include "sim/subtick_engine.cpp"
#include <cstdio>

namespace {
using mc::input::Camera1000Hz;
using namespace mc::retained;

constexpr int64_t kPub = 1000000, kPeriod = 10000;
constexpr uint32_t kSeq = 17;

struct Fixture {
	friend void Seed(Fixture, int16_t, int64_t, float, float);
};
template<auto Slots, auto Sub, auto Cached>
struct Access {
	friend void Seed(Fixture, int16_t mode, int64_t pub, float start, float end)
	{
		auto &cam = Camera1000Hz::Instance();
		cam.*Cached = UINT64_MAX;
		auto &s = (cam.*Slots)[1];
		s.frameId = 1;
		s.mode = mode;
		s.hasTarget = s.subTickAllowed = s.mouseIgnored = true;
		s.snapped = false;
		s.publishQpc = kPub - kPeriod;
		s.simPeriodQpc = kPeriod;
		auto &sub = cam.*Sub;
		sub.baseFrameId = 1;
		sub.valid = sub.mouseIgnored = true;
		sub.mode = mode;
		sub.publishQpc = pub;
		sub.periodQpc = pub == kPub + 311200 ? 200000 : kPeriod;
		sub.prevTargetPos[0] = start;
		sub.currTargetPos[0] = end;
	}
};
template struct Access<&Camera1000Hz::m_snaps, &Camera1000Hz::m_subCam, &Camera1000Hz::m_rtCachedFrameId>;

bool Check(int64_t now, float expected, bool visible)
{
	D3DMATRIX view{};
	float alpha{}, scale{}, radar{}, pos[3]{}, root[3]{}, bone[3]{};
	if (!Camera1000Hz::Instance().BuildLiveView(view, alpha, scale, radar, now, 1)) return false;
	mc::input::ExtractViewCamPos(view, pos);
	LiveRigidDelta d{};
	const bool veh = ReadLocalVehicleLiveDeltaOnly(kSeq, d, now);
	const bool driver = ReadLocalPedLiveBoneDeltaOnly(kSeq, 0, bone, now);
	const bool tracked = ReadRtLocalVehRootPos(root, now);
	if (ReadLocalVehicleLiveDeltaOnly(kSeq + kAnchorSlots, d, now)) return false;
	if (veh != visible || driver != visible || tracked != visible ||
	    (visible && (fabsf(pos[0] - expected) > 0.0001f || fabsf(root[0] - expected) > 0.0001f ||
	                 fabsf(bone[0] - expected) > 0.0001f || fabsf(d.deltaPos[0] - expected) > 0.0001f))) {
		std::printf("age=%lld us camera=%.4f chassis=%.4f driver=%.4f active=%d/%d/%d expected=%.4f\n",
		            now - kPub, pos[0], d.deltaPos[0], bone[0], veh, driver, tracked, expected);
		return false;
	}
	return true;
}

int Run(int16_t mode, float step)
{
	g_rtSnapValid = false;
	g_snap.prevVeh.pos[0] = g_snap.prevNode[0].pos[0] = 0;
	g_snap.hasVeh = g_snap.hasPrevVeh = g_snap.hasPrev = true;
	g_snap.vehPublishQpc = g_snap.publishQpc = kPub;
	g_snap.vehPeriodQpc = g_snap.periodQpc = kPeriod;
	g_snap.boneCount = 1;
	g_snap.currVeh.pos[0] = g_snap.currNode[0].pos[0] = step;
	g_snap.prevVeh.quat[3] = g_snap.currVeh.quat[3] = 1;
	g_snap.prevNode[0].quat[3] = g_snap.currNode[0].quat[3] = 1;
	auto &a = g_snap.anchors[kSeq & (kAnchorSlots - 1)];
	a.frameSeq = kSeq;
	a.capQpc = kPub - kPeriod;
	a.hasVeh = a.hasPed = true;
	a.capVeh.quat[3] = 1;
	a.vehCount = a.pedBoneCount = 1;
	a.vehIds[0] = 11;
	Seed(Fixture{}, mode, kPub, 0, step);
	int errors = !Check(kPub + 5000, step / 2, true);
	for (const int age : { 10000, 101300, 237000, 249999, 250000, 250001, 260300, 311200, 366667 })
		errors += !Check(kPub + age, step, true);
	Seed(Fixture{}, mode, kPub + 1, 0, step);
	errors += !Check(kPub + 311200, step, false);
	Seed(Fixture{}, 4, kPub, 0, step);
	errors += !Check(kPub + 311200, step, false);
	// After a long gap the live pose discards its history even for travel below the 60 m cut.
	constexpr int64_t resume = kPub + 311200;
	RigidPose next = g_snap.currVeh;
	next.pos[0] = step + 28.0f;
	AdvanceVehSnapLocked(next, resume, 200000, true);
	AdvancePedSnapLocked(&next, 1, resume, 200000, true);
	Seed(Fixture{}, mode, resume, step, next.pos[0]);
	errors += !Check(resume, next.pos[0], true);
	errors += !Check(resume + 5000, next.pos[0], true);
	errors += !Check(resume + 10000, next.pos[0], true);
	errors += !Check(resume + 100000, next.pos[0], true);
	errors += !Check(resume + 200000, next.pos[0], true);
	return errors;
}
bool CheckOccupant(float carStep, float pedStep, bool pedFirst, bool sameTick, bool follows)
{
	g_rtSnapValid = false;
	g_snap.hasPrev = g_snap.hasPrevVeh = false;
	g_snap.hasVeh = true;
	g_snap.boneCount = 1;
	g_snap.vehPublishQpc = g_snap.publishQpc = kPub;
	g_snap.vehPeriodQpc = g_snap.periodQpc = kPeriod;
	RigidPose car{};
	car.quat[3] = car.scale[0] = car.scale[1] = car.scale[2] = 1;
	g_snap.currVeh = g_snap.currNode[0] = car;
	g_reg.invBind[0].right.x = g_reg.invBind[0].up.y = g_reg.invBind[0].at.z = 1;
	RigidPose ped = car;
	car.pos[0] = carStep;
	ped.pos[0] = pedStep;
	constexpr int64_t pub = kPub + kPeriod;
	const int64_t carTime = sameTick ? pub : pub - 1;
	if (pedFirst) AdvancePedSnapLocked(&ped, 1, pub, kPeriod, true);
	AdvanceVehSnapLocked(car, carTime, kPeriod, true);
	if (!pedFirst) AdvancePedSnapLocked(&ped, 1, pub, kPeriod, true);

	// The render thread consumes both the skinned mesh and the world-space root.
	float root[3]{}, skinned[kMaxLocalLiveBones * 12]{};
	uint32_t count = 0;
	if (!ReadRtLocalPedRootPos(root, pub + kPeriod / 2) ||
	    !ReadLocalPedLivePose(skinned, count, pub + kPeriod / 2) || count != 1) return false;
	const float expected = follows ? pedStep / 2 : pedStep;
	return fabsf(root[0] - expected) < 0.0001f && fabsf(skinned[3] - expected) < 0.0001f;
}

}

int main()
{
	mc::g_cfg.cameraInterp = true;
	mc::g_cfg.rawInput1000Hz = false;
	mc::sim::g_subtickActive = 1;
	mc::retained::g_active.store(true);
	mc::retained::g_qpcFreq = 1000000;
	int errors = 0;
	constexpr int16_t modes[]{3, 18, 22};
	for (const int16_t mode : modes)
		errors += Run(mode, 669.0f / 360.0f);
	for (bool pedFirst : { false, true }) {
		for (float step : { 5.30f, 8.0f, 11.0f, -6.0f, 12.0f })
			errors += !CheckOccupant(step, step, pedFirst, true, true);
		errors += !CheckOccupant(5.30f, 5.35f, pedFirst, true, true);
		errors += !CheckOccupant(0, 6, pedFirst, true, false);
		errors += !CheckOccupant(6, -6, pedFirst, true, false);
		errors += !CheckOccupant(6, 6, pedFirst, false, false);
		errors += !CheckOccupant(13, 13, pedFirst, true, false);
		errors += !CheckOccupant(2, 2, pedFirst, true, true);
	}
	std::printf("vehicle_stall errors=%d\n", errors);
	return errors != 0;
}
