// Copyright (c) 2026 Softik Inquisitor (https://t.me/softik_inquisitor). SPDX-License-Identifier: CC-BY-NC-SA-4.0.
#include "../src/core/debug_session_cam.cpp"

namespace mc {
std::atomic<bool> g_debugSessionActive{true};
}

namespace {

void Record(uint64_t frame, float x, float yaw, float pitch, bool useSub)
{
	mc::DebugCamRenderSample sample{};
	sample.frameId = frame;
	sample.mode = 18;
	sample.outPos[0] = x;
	sample.outYaw = yaw;
	sample.outPitch = pitch;
	sample.useSub = useSub;
	mc::DebugSessionRecordCamRender(sample);
}

bool Check(bool ok, const char *message)
{
	if (!ok) std::fprintf(stderr, "[FAIL] %s\n", message);
	return ok;
}

} // namespace

int main()
{
	using namespace mc;
	DebugSessionCamReset();
	Record(6914, -0.928f, -2.715f, -0.330f, true);
	Record(6915, 0.0f, -2.715f, -0.335f, true);
	Record(6949, -32.933f, 3.015f, -0.352f, false);
	Record(6949, -33.044f, 3.015f, -0.352f, false);
	Record(6950, -31.678f, 3.040f, -0.349f, false);

	std::string report;
	DebugSessionCamAppendReport(report);
	bool ok = Check(g_cs.handoffCnt == 2 && fabsf(g_cs.hoMaxPosCm - 136.6f) < 0.01f,
	                "Separated handoff samples treated as one 3293.3 cm camera jump");
	ok &= Check(g_cs.topJumpCnt == 3 && g_cs.bestPosFId == 6950 && g_cs.bestTraceFId != 6949,
	            "The gap displaced real handoff and replay samples in the jump trace");
	ok &= Check(g_cs.subExitCnt == 0 && g_cs.posReversals == 1,
	            "Camera direction or subtick state compared across an unobserved interval");
	ok &= Check(report.find("Sample gaps: count=1") != std::string::npos &&
	            report.find("6915->6949") != std::string::npos &&
	            report.find("3293.3cm") != std::string::npos &&
	            report.find("f=6949 GAP") != std::string::npos,
	            "The unobserved interval and its displacement were lost from diagnostics");
	if (!ok) return 1;
	std::puts("Camera diagnostics distinguish missing samples, adjacent simulation handoffs and replay");
	return 0;
}
