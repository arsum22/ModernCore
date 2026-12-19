// Copyright (c) 2026 Softik Inquisitor. SPDX-License-Identifier: CC-BY-NC-SA-4.0
#pragma once

#include "stall_progress.h"
#include <charconv>
#include <math.h>
#include <stdint.h>

namespace mc {

inline int32_t DriveMilli(float value)
{
	if (!(value > -2147483.f && value < 2147483.f)) return INT32_MIN;
	return static_cast<int32_t>(value * 1000.0 + (value < 0 ? -0.5 : 0.5));
}

// [SimThread] Relative displacements only. Never retain vehicle identities or world coordinates.
struct DebugDriveTick {
	StallSnapshot progress{false, -1, -1, -1, 0, false};
	enum : uint32_t { Observed = 1, Local = 2, Tracked = 4, HasStep = 8, Continuous = 16, Full = 32 };
	uint32_t flags{}, snaps{}, wheels{}, remote{}, remoteMissing{}, remoteReversed{}, remoteStill{};
	int32_t dx{}, dy{}, dz{}, turn{}, remoteMax{};

	void Vehicle(bool local, const float *pos, const float *prev, const float *quat, const float *prevQuat,
	             const float *older)
	{
		if (local) flags |= Tracked;
		else ++remote;
		if (!prev) {
			if (!local) ++remoteMissing;
			return;
		}
		const float x = pos[0] - prev[0], y = pos[1] - prev[1], z = pos[2] - prev[2];
		if (local) {
			flags |= HasStep;
			if (older) flags |= Continuous;
			dx = DriveMilli(x); dy = DriveMilli(y); dz = DriveMilli(z);
			const float dot = fabsf(quat[0] * prevQuat[0] + quat[1] * prevQuat[1] +
			                        quat[2] * prevQuat[2] + quat[3] * prevQuat[3]);
			turn = DriveMilli(2.f * acosf(dot > 1.f ? 1.f : dot));
			return;
		}
		const float length = sqrtf(x*x + y*y + z*z);
		const auto mm = DriveMilli(length);
		if (mm > remoteMax) remoteMax = mm;
		if (mm == 0) ++remoteStill;
		if (older && length > 0.02f) {
			const float a = prev[0] - older[0], b = prev[1] - older[1], c = prev[2] - older[2];
			const float last = sqrtf(a*a + b*b + c*c);
			if (last > 0.02f && x*a + y*b + z*c < -0.5f * length * last) ++remoteReversed;
		}
	}
};

// [RenderThread] Scope spans one executor invocation, including an already recorded command list.
struct DebugDriveExec {
	enum : uint32_t {
		NoLive = 1, NoSnapshot = 2, WrongSeq = 4, NoVehicle = 8, NoAnchor = 16,
		BadSlots = 32, Stale = 64, CameraFallback = 128, NoPrev = 256, CameraSnap = 512,
		Rejected = 1024, UploadFailed = 2048, InvalidSlot = 4096, NoPeriod = 8192, TrackerGap = 16384
	};
	uint32_t seq, capture, reasons, slots, applied, radar, clipped, emptyClip, cachedRadar;
	uint32_t hiZ, fastCam, visReset, cpuCut, evicted, budget, allocFail;
	bool live, pose, reversed;
	float alpha, yaw, ageMs, periodMs, poseAlpha, stepM, dtMs, turnDeg;
};

inline thread_local DebugDriveExec *g_driveExec = nullptr;

class DebugDriveScope {
public:
	DebugDriveScope(uint32_t capture, uint32_t seq, bool live, float alpha, float yaw)
	    : m_prev(g_driveExec)
	{
		if (capture) {
			m_data = {};
			m_data.capture = capture;
			m_data.seq = seq;
			m_data.live = live;
			m_data.alpha = alpha;
			m_data.yaw = yaw;
			g_driveExec = &m_data;
		} else if (m_prev) g_driveExec = nullptr;
	}
	~DebugDriveScope() { if (g_driveExec != m_prev) g_driveExec = m_prev; }
private:
	DebugDriveExec *m_prev;
	DebugDriveExec m_data;
};

// [SimThread/RenderThread] Fold repeated executions into their original tick under g_extraLock.
struct DebugDriveRow {
	DebugDriveTick sim;
	uint32_t execs, live, pose, applied, reasons, slots, reversed, still;
	uint32_t radar, clipped, emptyClip, cachedRadar, hiZ, fastCam, visReset, cpuCut, evicted, budget, allocFail;
	int32_t alphaFirst, alphaLast, alphaBack, yawMin, yawMax;
	int32_t ageMax, period, poseFirst, poseLast, poseBack, stepMax, stepDt, turnMax;

	void Observe(const DebugDriveExec &e)
	{
		const auto a = DriveMilli(e.alpha), yaw = DriveMilli(e.yaw);
		if (!execs) {
			alphaFirst = a;
			yawMin = yawMax = yaw;
		} else if (a < alphaLast) ++alphaBack;
		++execs;
		live += e.live;
		alphaLast = a;
		if (yaw < yawMin) yawMin = yaw;
		if (yaw > yawMax) yawMax = yaw;
		reasons |= e.reasons;
		if (e.slots > slots) slots = e.slots;
		if (e.slots) {
			const auto age = DriveMilli(e.ageMs);
			if (age > ageMax) ageMax = age;
			period = DriveMilli(e.periodMs);
		}
		applied += e.applied != 0;
		if (e.pose) {
			const auto t = DriveMilli(e.poseAlpha);
			if (!pose) poseFirst = t;
			else if (t < poseLast) ++poseBack;
			++pose;
			poseLast = t;
			const auto mm = DriveMilli(e.stepM), turn = DriveMilli(e.turnDeg);
			if (turn > turnMax) turnMax = turn;
			if (e.dtMs > 0) {
				if (!mm) ++still;
				if (mm > stepMax) { stepMax = mm; stepDt = DriveMilli(e.dtMs); }
				reversed += e.reversed;
			}
		}
		radar += e.radar;
		clipped += e.clipped;
		emptyClip += e.emptyClip;
		cachedRadar += e.cachedRadar;
		hiZ |= e.hiZ;
		fastCam += e.fastCam;
		visReset += e.visReset;
		cpuCut += e.cpuCut;
		evicted += e.evicted;
		budget += e.budget;
		allocFail += e.allocFail;
	}

	static constexpr char kColumns[] =
	    "frame,seq,vehicle_flags,dx_mm,dy_mm,dz_mm,turn_mrad,snaps,wheel_fallback,remote,remote_missing,"
	    "remote_reversed,remote_still,remote_max_mm,execs,live,alpha_first,alpha_last,alpha_back,"
	    "poses,applied,reason_mask,slots,age_max_us,period_us,pose_first,pose_last,pose_back,"
	    "rt_step_mm,rt_dt_us,rt_turn_mdeg,rt_reversed,rt_still,yaw_min_mrad,yaw_max_mrad,radar,clip,"
	    "empty_clip,cached_radar,hiz_mask,fast_cam,vis_reset,cpu_cut,evicted,tex_budget,tex_fail,"
	    "rt_age_ms,return_age_ms,accepted_age_ms,accepted_frame_lo31,accepted_replay\n";

	size_t Write(char (&line)[640], uint64_t frame, uint32_t seq) const
	{
		char *p = line;
		auto add = [&](auto v) {
			p = std::to_chars(p, line + sizeof(line), v).ptr;
			*p++ = ',';
		};
		static_assert(21 + 50 * 12 <= sizeof(line));
		add(frame); add(seq); add(sim.flags); add(sim.dx); add(sim.dy); add(sim.dz); add(sim.turn);
		add(sim.snaps); add(sim.wheels); add(sim.remote); add(sim.remoteMissing); add(sim.remoteReversed);
		add(sim.remoteStill); add(sim.remoteMax); add(execs); add(live); add(alphaFirst); add(alphaLast);
		add(alphaBack); add(pose); add(applied); add(reasons); add(slots); add(ageMax); add(period);
		add(poseFirst); add(poseLast); add(poseBack); add(stepMax); add(stepDt); add(turnMax);
		add(reversed); add(still); add(yawMin); add(yawMax); add(radar); add(clipped); add(emptyClip);
		add(cachedRadar); add(hiZ); add(fastCam); add(visReset); add(cpuCut); add(evicted); add(budget); add(allocFail);
		add(sim.progress.renderAge); add(sim.progress.attemptAge); add(sim.progress.acceptedAge);
		add(sim.progress.acceptedFrame); add(static_cast<uint32_t>(sim.progress.replay));
		p[-1] = '\n';
		return static_cast<size_t>(p - line);
	}
};

} // namespace mc
