// Copyright (c) 2026 Softik Inquisitor (https://t.me/softik_inquisitor). SPDX-License-Identifier: CC-BY-NC-SA-4.0 (see LICENSE).
#include <windows.h>
static bool forceFallback;
static FARPROC WINAPI ResolveSymbol(HMODULE module, LPCSTR name)
{
	if (forceFallback) return nullptr;
	return GetProcAddress(module, name);
}
#define GetProcAddress ResolveSymbol
#include "core/job_system.cpp"
#undef GetProcAddress
#include <cstdio>

namespace mc {
static int starts;
void LogInfo(const char *, ...) { ++starts; }
} // namespace mc

static void Visit(uint32_t begin, uint32_t end, void *ctx)
{
	auto *hits = static_cast<LONG *>(ctx);
	for (uint32_t i = begin; i < end; ++i) InterlockedIncrement(hits + i);
}

struct Probe {
	HANDLE entered, resume;
	DWORD owner;
	LONG hits[257]{};
};

static void PausedVisit(uint32_t begin, uint32_t end, void *ctx)
{
	auto &p = *static_cast<Probe *>(ctx);
	if (GetCurrentThreadId() == p.owner) SetEvent(p.entered);
	if (WaitForSingleObject(p.resume, 5000) != WAIT_OBJECT_0) return;
	Visit(begin, end, p.hits);
}

static DWORD WINAPI Produce(void *ctx)
{
	auto &p = *static_cast<Probe *>(ctx);
	p.owner = GetCurrentThreadId();
	mc::JobSystem::Instance().ParallelFor(257, 17, PausedVisit, ctx);
	return 0;
}

static DWORD WINAPI Stop(void *)
{
	mc::JobSystem::Instance().Shutdown();
	return 0;
}

struct ProbeState {
	friend bool Stopping(ProbeState);
	friend bool WorkersToldToExit(ProbeState);
};

template<auto State, auto Shutdown>
struct Access {
	friend bool Stopping(ProbeState)
	{
		return InterlockedCompareExchange(&(mc::JobSystem::Instance().*State), 0, 0) >= 3;
	}
	friend bool WorkersToldToExit(ProbeState)
	{
		return InterlockedCompareExchange(&(mc::JobSystem::Instance().*Shutdown), 0, 0) != 0;
	}
};
template struct Access<&mc::JobSystem::m_state, &mc::JobSystem::m_shutdown>;

static bool StopDuringWork()
{
	auto &pool = mc::JobSystem::Instance();
	pool.InitLazy();
	if (!pool.WorkerCount()) {
		pool.Shutdown();
		return true;
	}
	Probe p{ CreateEventW(nullptr, TRUE, FALSE, nullptr), CreateEventW(nullptr, TRUE, FALSE, nullptr), 0 };
	HANDLE producer = CreateThread(nullptr, 0, Produce, &p, 0, nullptr);
	if (!producer || WaitForSingleObject(p.entered, 5000) != WAIT_OBJECT_0) return false;
	HANDLE stop = CreateThread(nullptr, 0, Stop, nullptr, 0, nullptr);
	const ULONGLONG deadline = GetTickCount64() + 5000;
	while (!Stopping(ProbeState{}) && GetTickCount64() < deadline) SwitchToThread();
	LONG inlineHits[32]{};
	pool.ParallelFor(32, 8, Visit, inlineHits);
	bool ok = Stopping(ProbeState{}) && !WorkersToldToExit(ProbeState{});
	SetEvent(p.resume);
	for (HANDLE h : { producer, stop }) {
		if (WaitForSingleObject(h, 5000) != WAIT_OBJECT_0) return false;
		CloseHandle(h);
	}
	CloseHandle(p.entered);
	CloseHandle(p.resume);
	for (LONG n : p.hits) if (n != 1) ok = false;
	for (LONG n : inlineHits) if (n != 1) ok = false;
	return ok && pool.WorkerCount() == 0;
}

static int RunCycles()
{
	if (!StopDuringWork()) {
		puts("FAIL shutdown retired workers while a producer was active");
		return 4;
	}
	mc::starts = 0;
	auto &pool = mc::JobSystem::Instance();
	uint32_t workers = 0;
	for (int cycle = 1; cycle <= 4; ++cycle) {
		pool.InitLazy();
		pool.InitLazy();
		if (cycle == 1) workers = pool.WorkerCount();
		if (mc::starts != cycle || pool.WorkerCount() != workers) {
			puts("FAIL pool did not restart exactly once after device recreation");
			pool.Shutdown();
			return 1;
		}
		LONG hits[257]{};
		for (int wave = 0; wave < 40; ++wave) pool.ParallelFor(257, 17, Visit, hits);
		pool.Shutdown();
		pool.Shutdown();
		pool.ParallelFor(257, 17, Visit, hits);
		if (pool.WorkerCount() || mc::starts != cycle) return 2;
		for (LONG hit : hits) if (hit != 41) return 3;
	}
	std::printf("Job system restarted with %u workers, all ranges visited once\n", workers);
	return 0;
}

int main()
{
	const int native = RunCycles();
	if (native != 0) return native;
	forceFallback = true;
	return RunCycles();
}
