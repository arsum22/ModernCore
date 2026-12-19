// Copyright (c) 2026 Softik Inquisitor. SPDX-License-Identifier: CC-BY-NC-SA-4.0
#pragma once

#include <cstdint>
#include <cstdio>
#include <string>

namespace mc {

// [Session lock -> report worker] Local cadence matters more than the cap on an uncapped display.
struct DebugJitter {
	struct Event {
		uint64_t frame;
		uint32_t dt, base, prev, next, exec, present, pace, elapsed, ordinal, target;
		bool replay;
	};
	static constexpr unsigned kWindow = 9, kKeep = 24;
	uint32_t recent[kWindow]{}, sorted[kWindow]{}, count{}, cursor{}, prev{}, target{}, ordinal{};
	uint32_t total[2]{}, pending = 2 * kKeep;
	uint64_t excessUs{}, lastFrame{};
	Event events[2 * kKeep]{};

	void Break()
	{
		cursor = count = prev = 0;
		pending = 2 * kKeep;
	}

	static uint32_t Us(float ms)
	{
		return ms > 0 && ms < 4294967.f ? static_cast<uint32_t>(ms * 1000.0 + 0.5) : 0;
	}

	Event *Record(bool sim, uint64_t frame, float ms, uint32_t hz, bool replay,
	              float execMs, float presMs, float paceMs)
	{
		const auto dt = Us(ms);
		if (!dt) { Break(); return nullptr; }
		if (target != hz || (sim && frame && lastFrame && frame != lastFrame + 1)) Break();
		++ordinal;
		target = hz;
		lastFrame = frame;
		if (pending < 2 * kKeep) events[pending].next = dt;
		pending = 2 * kKeep;
		const uint32_t base = count ? sorted[count / 2] : 0;
		// Use the preceding window only. A large spike cannot raise its own threshold.
		if (count >= 5 && dt > base && dt - base >= 500 && (dt - base) * 4ull >= base) {
			const unsigned group = dt < (sim ? 15000u : 12000u) ? 0u : 1u;
			const unsigned start = group * kKeep;
			const uint32_t n = total[group]++;
			excessUs += dt - base;
			if (n < kKeep) pending = start + n;
			else {
				uint32_t smallest = dt - base;
				for (unsigned i = start; i < start + kKeep; ++i) {
					const auto &s = events[i];
					if (s.dt - s.base < smallest) { smallest = s.dt - s.base; pending = i; }
				}
			}
			if (pending < 2 * kKeep)
				events[pending] = {frame, dt, base, prev, 0, Us(execMs), Us(presMs), Us(paceMs), 0, ordinal, hz, replay};
		}
		if (count == kWindow) {
			unsigned i = 0;
			while (i < count && sorted[i] != recent[cursor]) ++i;
			for (; i + 1 < count; ++i) sorted[i] = sorted[i + 1];
			--count;
		}
		unsigned i = count++;
		while (i && sorted[i - 1] > dt) { sorted[i] = sorted[i - 1]; --i; }
		sorted[i] = recent[cursor] = prev = dt;
		cursor = (cursor + 1) % kWindow;
		return pending < 2 * kKeep ? &events[pending] : nullptr;
	}

	void Append(std::string &out, const char *stream) const
	{
		char line[384];
		const unsigned kept = (total[0] < kKeep ? total[0] : kKeep) + (total[1] < kKeep ? total[1] : kKeep);
		sprintf_s(line, "[MC_CADENCE stream=%s intervals=%u short=%u long=%u kept=%u excessUs=%llu "
		          "window=9 minHistory=5 minExtraUs=500 minExtraPct=25]\n", stream, ordinal, total[0], total[1], kept, excessUs);
		out += line;
		for (const auto &e : events) {
			if (!e.dt) continue;
			sprintf_s(line, "[MC_JITTER stream=%s frame=%llu dtUs=%u baseUs=%u prevUs=%u nextUs=%u "
			          "execUs=%u presentUs=%u paceUs=%u elapsedUs=%u ordinal=%u target=%u replay=%d]\n",
			          stream, e.frame, e.dt, e.base, e.prev, e.next, e.exec, e.present, e.pace,
			          e.elapsed, e.ordinal, e.target, e.replay);
			out += line;
		}
	}
};

} // namespace mc
