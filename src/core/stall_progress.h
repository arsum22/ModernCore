// Copyright (c) 2026 Softik Inquisitor (https://t.me/softik_inquisitor). SPDX-License-Identifier: CC-BY-NC-SA-4.0 (see LICENSE).
#pragma once

#include <atomic>
#include <stdint.h>

namespace mc {

struct StallSnapshot {
	bool started;
	int32_t renderAge, attemptAge, acceptedAge;
	uint32_t acceptedFrame;
	bool replay;
};

class StallProgress {
public:
	void Reset()
	{
		m_started.store(false, std::memory_order_relaxed);
		m_render.store(0, std::memory_order_relaxed);
		m_attempt.store(0, std::memory_order_relaxed);
		m_accepted.store(0, std::memory_order_relaxed);
	}

	void SimBeat()
	{
		if (!m_started.load(std::memory_order_relaxed)) m_started.store(true, std::memory_order_release);
	}

	void RenderBeat(uint32_t now)
	{
		m_render.store(kValid | now, std::memory_order_release);
	}

	void Present(uint32_t now, uint32_t frame, bool replay, bool accepted)
	{
		m_attempt.store(kValid | now, std::memory_order_release);
		if (!accepted) return;
		// Keep the accepted frame, replay flag and timestamp coherent even on x86.
		const uint64_t id = static_cast<uint64_t>(frame & kFrameMask) << 32u;
		m_accepted.store(id | (replay ? kReplay : 0ull) | now, std::memory_order_release);
	}

	StallSnapshot Sample(uint32_t now) const
	{
		const auto age = [now](uint64_t stamp) -> int32_t {
			if (!stamp) return -1;
			const uint32_t diff = now - static_cast<uint32_t>(stamp);
			// The renderer can advance between sampling the clock and reading its stamp.
			return diff > INT32_MAX ? 0 : static_cast<int32_t>(diff);
		};
		const uint64_t last = m_accepted.load(std::memory_order_acquire);
		return { m_started.load(std::memory_order_acquire), age(m_render.load(std::memory_order_acquire)),
		         age(m_attempt.load(std::memory_order_acquire)), age(last),
		         static_cast<uint32_t>(last >> 32u) & kFrameMask, (last & kReplay) != 0 };
	}

private:
	static constexpr uint64_t kValid = 1ull << 32u;
	static constexpr uint64_t kReplay = 1ull << 63u;
	static constexpr uint32_t kFrameMask = 0x7fffffffu;
	std::atomic<bool> m_started{false}; // [Atomic: SimThread->Watchdog]
	std::atomic<uint64_t> m_render{0}; // [Atomic: RenderThread->Watchdog]
	std::atomic<uint64_t> m_attempt{0}, m_accepted{0}; // [Atomic: RenderThread->Watchdog]
};

alignas(64) inline StallProgress g_stallProgress{};

} // namespace mc
