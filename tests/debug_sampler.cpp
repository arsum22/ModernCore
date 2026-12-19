// Copyright (c) 2026 Softik Inquisitor (https://t.me/softik_inquisitor). SPDX-License-Identifier: CC-BY-NC-SA-4.0 (see LICENSE).
#include <windows.h>

UINT OversizedDirectory(char *buffer, UINT size)
{
	GetModuleFileNameA(nullptr, buffer, size);
	return size + 1;
}

static HANDLE idleSeen = nullptr;
static void SamplerSleep(DWORD interval);

#define Sleep SamplerSleep
#define GetWindowsDirectoryA OversizedDirectory
#include "core/debug_cpu_profiler.cpp"
#undef GetWindowsDirectoryA
#undef Sleep

static void SamplerSleep(DWORD interval)
{
	// Observe the worker's own counter after the idle branch, without a cross-thread polling race.
	if (mc::g_sleepCnt) SetEvent(idleSeen);
	Sleep(interval);
}

namespace mc {
std::atomic<bool> g_debugSessionActive{false};
std::atomic<bool> g_simInPaceSleep{true};
bool IsGta10US() { return false; }
} // namespace mc

int main()
{
	using namespace mc;
	const auto modules = SnapshotModules();
	const auto *self = FindMod(modules, reinterpret_cast<uintptr_t>(GetModuleHandleA(nullptr)));
	if (!self || self->isSystem) {
		puts("FAIL oversized Windows path hid the application from the CPU profile");
		return 6;
	}
	// The worker can run before SessionStart publishes active. Keep the test on the idle branch.
	idleSeen = CreateEventA(nullptr, TRUE, FALSE, nullptr);
	if (!idleSeen) return 13;
	for (int i = 0; i < 2; ++i) {
		ResetEvent(idleSeen);
		g_debugSessionActive.store(false);
		StartCpuProfiler(GetCurrentThreadId());
		if (!g_profThread || WaitForSingleObject(g_profThread, 50) != WAIT_TIMEOUT) {
			StopCpuProfiler();
			puts("FAIL sampler exited before session activation");
			return 1;
		}
		g_debugSessionActive.store(true);
		const DWORD observed = WaitForSingleObject(idleSeen, 2000);
		g_debugSessionActive.store(false);
		std::string out;
		AppendCpuProfilerReport(out, 0, nullptr, 0);
		if (observed != WAIT_OBJECT_0 || g_profThread || !g_sleepCnt || out.find("sampler=idle") == out.npos) return 2;
		out.clear();
		AppendCpuProfilerReport(out, 0, nullptr, 0);
		if (out.find("sampler=off") == out.npos || out.find("SimThread=") != out.npos) return 3;
	}
	CloseHandle(idleSeen);
	StartCpuProfiler(0);
	std::string failed;
	AppendCpuProfilerReport(failed, 0, nullptr, 0);
	if (failed.find("sampler=open_failed") == failed.npos) return 4;
	g_samples = {{100, {1}, 1}, {101, {2}, 1}, {350, {3}, 1}};
	g_requested = true;
	g_failure = nullptr;
	DebugSimCpuSample tick{};
	tick.frameId = 44;
	tick.gameBeginQpc = 100;
	tick.sceneBeginQpc = 350;
	tick.sceneEndQpc = 380;
	tick.presentBeginQpc = 380;
	std::string phases;
	AppendCpuProfilerReport(phases, 0, &tick, 1);
	if (phases.find("f=44 phase=game samples=2") == phases.npos || phases.find("sceneSamples=1") == phases.npos) return 5;
	puts("debug_sampler: PASS early start, stop, repeated sessions, unavailable thread, silent isolation");
}
