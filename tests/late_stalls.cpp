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
#include "core/debug_session.cpp"

int main()
{
	using namespace mc;
	g_debugSessionActive.store(true);
	for (uint32_t i = 0; i < kMaxSpikes; ++i) {
		const float dt = i == 7u ? 17.0f : 25.0f;
		DebugSessionRecordSimTick(dt, 0, 0, 0, i, 0, 0, 100, 0);
		DebugSessionRecordRenderFrame(false, dt, 1, 1, 1, false, i);
	}
	DebugSessionRecordSimTick(311.2f, 1, 2, 3, 41, 7, 8, 100, 0);
	DebugSessionRecordRenderFrame(true, 194.0f, 2, 3, 4, false, 42);
	DebugSessionRecordSimTick(260.3f, 2, 3, 4, 43, 0, 0, 100, 0);
	DebugSessionRecordRenderFrame(false, 101.0f, 4, 5, 6, false, 44);
	DebugSessionRecordSimTick(16.0f, 0, 0, 0, 45, 0, 0, 100, 0);
	DebugSessionRecordRenderFrame(false, 13.0f, 0, 0, 0, false, 46);
	DebugSessionRecordRenderFrame(false, 401.0f, 0, 0, 0, true, 47);
	DebugSessionRecordSimTick(200.0f, 0, 0, 0, 48, 0, 0, 5, 0);
	g_debugSessionActive.store(false);

	const auto &s = g_sess.simSpikes;
	const auto &r = g_sess.rtSpikes;
	constexpr uint32_t last = kMaxSpikes - 1;
	const bool sim = g_sess.simSpikeTotal == kMaxSpikes + 3 && g_sess.simSpikeCount == kMaxSpikes && s[last-1].simDtMs == 311.2f &&
	                 s[last-1].dRb == 7 && s[last-1].dFnt == 8 && s[last].simDtMs == 260.3f &&
	                 s[last].texCrCnt == 43;
	const bool rt = g_sess.rtSpikeTotal == kMaxSpikes + 3 && g_sess.rtSpikeCount == kMaxSpikes && r[last-1].isReplay && r[last-1].dtMs == 194.0f &&
	                r[last-1].cmdBytes == 42 && r[last].dtMs == 101.0f && r[last].cmdBytes == 44;
	bool ordered = true;
	for (uint32_t i = 0; i < last - 1; ++i) {
		if (s[i].simDtMs != 25 || r[i].dtMs != 25 || s[i].texCrCnt != r[i].cmdBytes ||
		    s[i].texCrCnt >= s[i+1].texCrCnt) ordered = false;
	}
	std::printf("late stalls sim=%d rt=%d order=%d\n", sim, rt, ordered);
	return sim && rt && ordered ? 0 : 1;
}
