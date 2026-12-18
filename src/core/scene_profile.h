// Copyright (c) 2026 Softik Inquisitor (https://t.me/softik_inquisitor). SPDX-License-Identifier: CC-BY-NC-SA-4.0 (see LICENSE).
#pragma once

#include <algorithm>
#include <cstdint>
#include <vector>

namespace mc {

inline constexpr uint32_t kMaxStackDepth = 10u;

struct ProfSample {
	int64_t   qpc = 0;
	uintptr_t frames[kMaxStackDepth]{};
	uint8_t   depth = 0;
	uint8_t   phase = 0;
};

struct SceneProfile {
	const ProfSample *stack = nullptr;
	uint32_t total = 0, matching = 0;
};

// [Report worker] Count complete sampled stacks, never splice unrelated inclusive buckets into a path.
inline SceneProfile ProfileScene(const std::vector<ProfSample> &samples, int64_t start, int64_t end)
{
	SceneProfile result{};
	if (start <= 0 || start >= end) return result;
	auto it = std::lower_bound(samples.begin(), samples.end(), start,
	                           [](const ProfSample &s, int64_t qpc) { return s.qpc < qpc; });
	std::vector<const ProfSample *> rows;
	for (; it != samples.end() && it->qpc < end; ++it)
		if (it->depth) rows.push_back(&*it);
	result.total = static_cast<uint32_t>(rows.size());
	const auto less = [](const ProfSample *a, const ProfSample *b) {
		return std::lexicographical_compare(a->frames, a->frames + a->depth, b->frames, b->frames + b->depth);
	};
	std::sort(rows.begin(), rows.end(), less);
	for (uint32_t i = 0; i < result.total;) {
		uint32_t j = i + 1;
		while (j < result.total && !less(rows[i], rows[j])) ++j;
		if (j - i > result.matching) {
			result.stack = rows[i];
			result.matching = j - i;
		}
		i = j;
	}
	return result;
}

} // namespace mc
