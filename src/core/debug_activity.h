// Copyright (c) 2026 Softik Inquisitor (https://t.me/softik_inquisitor). SPDX-License-Identifier: CC-BY-NC-SA-4.0 (see LICENSE).
#pragma once

#include "debug_session.h"
#include <windows.h>

namespace mc {

// [SimThread] Only the presenting thread consumes its counters. Never combine time from other threads.
struct TickTimers {
	SectorActivity sectors{};
	GameEventActivity event{};
	int64_t ticks[TickActivity::Count]{};
	uint32_t calls[TickActivity::Count]{};
	int16_t moveX = 0, moveY = 0;
	uint8_t inputMask = 0;
	uint64_t shaderKey = 0;
	int64_t shaderMax = 0;

	void Pad(int16_t x, int16_t y, bool disabled, bool aim, bool sub)
	{
		moveX = x;
		moveY = y;
		inputMask = static_cast<uint8_t>(1 | (disabled ? 2 : 0) | (aim ? 4 : 0) | (sub ? 8 : 0));
	}

	void Add(TickActivity::Kind kind, int64_t elapsed)
	{
		if (elapsed < 0) return;
		ticks[kind] += elapsed;
		++calls[kind];
	}

	TickActivity Take(int64_t frequency)
	{
		TickActivity result{};
		if (frequency > 0) {
			const double scale = 1e6 / frequency;
			result.sectors = sectors;
			result.event = event;
			result.moveX = moveX;
			result.moveY = moveY;
			result.inputMask = inputMask;
			result.shaderKey = shaderKey;
			const double shaderUs = shaderMax * scale + 0.5;
			result.shaderMaxUs = shaderUs < UINT32_MAX ? static_cast<uint32_t>(shaderUs) : UINT32_MAX;
			for (int i = 0; i < TickActivity::Count; ++i) {
				const double us = ticks[i] * scale + 0.5;
				result.us[i] = us < UINT32_MAX ? static_cast<uint32_t>(us) : UINT32_MAX;
				result.calls[i] = calls[i];
			}
		}
		*this = {};
		return result;
	}
};
inline thread_local TickTimers g_tickTimers;

// [SimThread] Measure the client dispatch separately from suppressed subticks and ped bookkeeping.
inline void InvokeTimedGameEvent(void(__cdecl *callback)())
{
	if (!g_manualTrace.load(std::memory_order_relaxed)) {
		callback();
		return;
	}
	const DWORD savedError = GetLastError();
	const auto capture = g_debugCaptureId.load(std::memory_order_acquire);
	FILETIME creation{}, exit{}, k0{}, u0{}, k1{}, u1{};
	const bool before = GetThreadTimes(GetCurrentThread(), &creation, &exit, &k0, &u0) != FALSE;
	LARGE_INTEGER start{}, stop{};
	QueryPerformanceCounter(&start);
	SetLastError(savedError);
	callback();
	const DWORD clientError = GetLastError();
	QueryPerformanceCounter(&stop);
	const bool after = GetThreadTimes(GetCurrentThread(), &creation, &exit, &k1, &u1) != FALSE;
	if (capture && g_debugCaptureId.load(std::memory_order_acquire) == capture) {
		const auto delta = [before, after](FILETIME a, FILETIME b) -> int64_t {
			const uint64_t x = (uint64_t(a.dwHighDateTime) << 32) | a.dwLowDateTime;
			const uint64_t y = (uint64_t(b.dwHighDateTime) << 32) | b.dwLowDateTime;
			return before && after && y >= x ? static_cast<int64_t>((y - x) / 10u) : -1;
		};
		g_tickTimers.event.Record(start.QuadPart, stop.QuadPart, delta(u0, u1), delta(k0, k1));
	}
	SetLastError(clientError);
}

inline int64_t StartDebugTimer()
{
	if (!g_manualTrace.load(std::memory_order_relaxed)) return 0;
	LARGE_INTEGER t{};
	QueryPerformanceCounter(&t);
	return t.QuadPart;
}

inline void EndDebugTimer(TickActivity::Kind kind, int64_t start)
{
	if (start) {
		LARGE_INTEGER end{};
		QueryPerformanceCounter(&end);
		g_tickTimers.Add(kind, end.QuadPart - start);
	}
}

struct DebugShaderTimer {
	int64_t start;
	uint64_t key;
	TickActivity::Kind kind = TickActivity::ShaderMiss;

	~DebugShaderTimer()
	{
		if (!start) return;
		LARGE_INTEGER end{};
		QueryPerformanceCounter(&end);
		const auto duration = end.QuadPart - start;
		g_tickTimers.Add(kind, duration);
		if (duration > g_tickTimers.shaderMax) {
			g_tickTimers.shaderMax = duration;
			g_tickTimers.shaderKey = key;
		}
	}
};

struct DebugTimer {
	TickActivity::Kind kind;
	int64_t start = StartDebugTimer();
	~DebugTimer() { EndDebugTimer(kind, start); }
};

} // namespace mc
