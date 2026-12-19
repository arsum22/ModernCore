// Copyright (c) 2026 Softik Inquisitor (https://t.me/softik_inquisitor). SPDX-License-Identifier: CC-BY-NC-SA-4.0 (see LICENSE).
#pragma once

#include "debug_session.h"
#include <windows.h>

namespace mc {

// [SimThread] Only the presenting thread consumes its counters. Never combine time from other threads.
struct TickTimers {
	int64_t ticks[TickActivity::Count]{};
	uint32_t calls[TickActivity::Count]{};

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

struct DebugTimer {
	TickActivity::Kind kind;
	int64_t start = StartDebugTimer();
	~DebugTimer() { EndDebugTimer(kind, start); }
};

} // namespace mc
