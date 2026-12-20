// Copyright (c) 2026 Softik Inquisitor. SPDX-License-Identifier: CC-BY-NC-SA-4.0
#include "core/debug_frame_trace.h"
#include "core/debug_breakdown.h"
#include "core/debug_jitter.h"

int main()
{
	using namespace mc;
	g_debugCaptureId.store(1);
	for (bool manual : {false, true}) {
		DebugFrameTrace trace;
		trace.Reset(manual);
		DebugSimCpuSample s{};
		s.targetHz = 20;
		s.workMs = 8;
		s.paceMs = 42;
		s.cameraMode = 18;
		for (unsigned i = 1; i <= 400; ++i) {
			s.frameId = i;
			s.frameSeq = i + 100;
			s.vehicleStepCm = i == 201 ? 0.f : 250.f;
			s.drive = {};
			s.drive.flags = DebugDriveTick::Observed | DebugDriveTick::Local;
			const float q[] = {0, 0, 0, 1}, prev[] = {0, 0, 0}, older[] = {-2.5f, 0, 0};
			const float now[] = {s.vehicleStepCm * 0.01f, 0, 0};
			s.drive.Vehicle(true, now, prev, q, q, older);
			s.drive.Vehicle(false, older, prev, q, q, older);
			s.drive.Vehicle(false, prev, nullptr, q, q, nullptr);
			if (s.drive.remoteReversed != 1 || s.drive.remoteMissing != 1) return 3;
			trace.Sim(s, i * 50000);
			DebugExecSnapshot exec{};
			exec.frameSeq = s.frameSeq;
			for (unsigned j = 0; j < 12; ++j) {
				DebugDriveScope sample(1, s.frameSeq, true, j / 12.f, -0.2f);
				auto &d = *g_driveExec;
				d.pose = true;
				d.applied = d.slots = 3;
				d.periodMs = 50;
				d.ageMs = 4.f * j;
				d.dtMs = 4;
				d.stepM = i == 201 ? 0.f : 0.2f;
				d.radar = j < 2;
				d.cachedRadar = j >= 2;
				if (j == 11 && i == 201) {
					d.pose = false;
					d.applied = 0;
					d.reasons = DebugDriveExec::Stale;
					d.ageMs = 320;
				}
				{
					DebugDriveScope old(2, s.frameSeq, true, 0.f, 0.f);
					trace.Exec(exec);
				}
				exec.isReplay = j != 0;
				exec.clExec = j >= 2;
				trace.Exec(exec);
			}
		}
		std::string report;
		trace.Append(report);
		if ((report.find("[MC_DRIVE_V1 kept=400 omitted=0]") != report.npos) != manual) {
			puts("FAIL: a 20 Hz stop with no CPU spike lacks per-tick pose, replay and map evidence");
			return 1;
		}
		if (manual && report.find("\n201,301,31,0,0,0,0,0,0,2,1,1,0,2500,12,12,0,917,0,11,11,64,3,320000,50000,"
		                          "0,0,0,0,0,0,0,11,-200,-200,2,0,0,10,") == report.npos) return 4;
		if (manual && report.find("\n202,302,31,2500,") == report.npos) return 5;
	}
	// 100 s mixed-rate Arizona drive. Keep the beginning when the other two tables leave room.
	DebugFrameTrace trip;
	trip.Reset(true);
	for (unsigned i = 1; i <= 2153; ++i) {
		DebugSimCpuSample s{};
		s.frameId = i + 7100;
		s.frameSeq = i + 7250;
		s.cameraMode = 18;
		s.targetHz = 20;
		s.workMs = 12.5f;
		s.paceMs = 37.5f;
		s.drive.flags = DebugDriveTick::Observed | DebugDriveTick::Local;
		trip.Sim(s, i * 46000);
	}
	std::string history;
	trip.Append(history);
	if (history.find("[MC_DRIVE_V1 kept=2153 omitted=0]") == history.npos ||
	    history.size() > DebugFrameTrace::kBodyLimit) {
		const auto at = history.find("[MC_DRIVE_V1 ");
		std::printf("FAIL 100s drive bytes=%zu %s\n", history.size(),
		            at == history.npos ? "missing" : history.substr(at, history.find('\n', at) - at).c_str());
		return 10;
	}
	// #179845: one non-replayable frame during an otherwise on-time 20 Hz drive.
	for (bool manual : {false, true}) {
		DebugFrameTrace trace;
		trace.Reset(manual);
		DebugSimCpuSample s{};
		s.targetHz = 20;
		s.frameId = 3627;
		s.frameSeq = 3758;
		s.workMs = 14;
		s.paceMs = 28;
		s.readbacks.count = 1;
		s.readbacks.totalMs = 2.996f;
		s.activity.sectors.deferred = 7;
		trace.Sim(s, 14150000);
		++s.frameId;
		++s.frameSeq;
		s.workMs = 11;
		s.paceMs = 35;
		s.drive.progress = {true, 16, 47, 47, 3627, false};
		s.previousReplayBlock = 1; // Synthetic surface blocker.
		s.readbacks = {};
		s.activity = {};
		s.activity.sectors.steps = 4;
		s.activity.sectors.stepUs = 300;
		trace.Sim(s, 14196000);
		s.activity = {};
		s.previousReplayBlock = UINT32_MAX;
		++s.frameId;
		trace.Sim(s, 14246000);
		s.frameId += 2;
		s.previousReplayBlock = 4;
		trace.Sim(s, 14346000);
		std::string out;
		trace.Append(out);
		if (!manual && !out.empty()) return 11;
		if (out.find("[MC_REPLAY_BLOCK frame=3628 ") != out.npos ||
		    out.find("[MC_REPLAY_BLOCK frame=3629 ") != out.npos) return 13;
		if (manual && (out.find("[MC_REPLAY_BLOCK frame=3627 mask=0x1 readbacks=1 readbackUs=2996]") == out.npos ||
		               out.find("[MC_STREAM_TOTAL steps=4 stepUs=300 heldForIdleEnd=7]") == out.npos)) {
			puts("FAIL normal sim interval lost the replay block and model queue history");
			return 12;
		}
	}
	trip.Reset(true);
	for (unsigned i = 1; i <= 2496; ++i) {
		DebugSimCpuSample s{};
		s.targetHz = 20;
		s.frameSeq = i + 110;
		s.frameId = 3229 + i;
		s.previousReplayBlock = i <= 10 ? 1u : 0u;
		trip.Sim(s, i * 48000);
	}
	history.clear();
	trip.Append(history);
	if (history.find("[MC_DRIVE_V1 kept=2496 omitted=0]") == history.npos ||
	    history.find("[MC_REPLAY_BLOCK omitted=1]") == history.npos ||
	    history.find("[MC_REPLAY_BLOCK frame=3230 ") != history.npos ||
	    history.find("[MC_REPLAY_BLOCK frame=3238 ") == history.npos ||
	    history.size() > DebugFrameTrace::kBodyLimit) return 14;
	DebugJitter jitter{};
	for (unsigned i = 1; i <= 100; ++i)
		if (jitter.Record(true, i, 50, 20, false, 0, 0, 0)) return 6;
	if (jitter.Record(true, 102, 500, 20, false, 0, 0, 0)) return 7;
	for (unsigned i = 103; i < 200; ++i) jitter.Record(true, i, 2, 500, false, 0, 0, 0);
	for (unsigned i = 200; i < 600; i += 2) {
		jitter.Record(true, i, 4, 500, false, 0, 0, 0);
		jitter.Record(true, i + 1, 2, 500, false, 0, 0, 0);
	}
	auto *late = jitter.Record(true, 600, 9, 500, false, 0, 0, 0);
	if (!late || late->base != 2000 || jitter.total[0] != 201) return 8;
	jitter.Break();
	if (jitter.Record(true, 601, 200, 500, false, 0, 0, 0) || late->next) return 9;
	DebugSimCpuSample stall{};
	stall.frameId = 7;
	stall.frameSeq = 98;
	stall.longGap = true;
	stall.workMs = 922.f;
	stall.drive.progress = {true, 4, 8, 8, 6, true};
	std::string out;
	DebugBreakdown::AppendIncident(out, stall);
	if (out.find("rtAgeMs=4 returnAgeMs=8 acceptedAgeMs=8 frameLo31=6 replay=1") == out.npos) {
		puts("FAIL: no render progress for a focused 922 ms stall after rollover");
		return 2;
	}
	puts("PASS 20 Hz, repeated frames, remote reversal, stale pose, cadence and stall progress");
	return 0;
}
