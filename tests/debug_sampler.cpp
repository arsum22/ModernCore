// Copyright (c) 2026 Softik Inquisitor (https://t.me/softik_inquisitor). SPDX-License-Identifier: CC-BY-NC-SA-4.0 (see LICENSE).
#include "core/debug_cpu_profiler.cpp"

namespace mc {
std::atomic<bool> g_debugSessionActive{false};
std::atomic<bool> g_simInPaceSleep{true};
bool IsGta10US() { return false; }
} // namespace mc

int main()
{
	using namespace mc;
	// The worker can run before SessionStart publishes active. Keep the test on the idle branch.
	for (int i = 0; i < 2; ++i) {
		g_debugSessionActive.store(false);
		StartCpuProfiler(GetCurrentThreadId());
		if (!g_profThread || WaitForSingleObject(g_profThread, 50) != WAIT_TIMEOUT) {
			StopCpuProfiler();
			puts("FAIL sampler exited before session activation");
			return 1;
		}
		g_debugSessionActive.store(true);
		Sleep(60);
		g_debugSessionActive.store(false);
		std::string out;
		AppendCpuProfilerReport(out, 0, nullptr, 0);
		if (g_profThread || !g_sleepCnt || out.find("sampler=idle") == out.npos) return 2;
		out.clear();
		AppendCpuProfilerReport(out, 0, nullptr, 0);
		if (out.find("sampler=off") == out.npos || out.find("SimThread=") != out.npos) return 3;
	}
	StartCpuProfiler(0);
	std::string failed;
	AppendCpuProfilerReport(failed, 0, nullptr, 0);
	if (failed.find("sampler=open_failed") == failed.npos) return 4;
	puts("debug_sampler: PASS early start, stop, repeated sessions, unavailable thread, silent isolation");
}
