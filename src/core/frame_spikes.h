// Copyright (c) 2026 Softik Inquisitor (https://t.me/softik_inquisitor). SPDX-License-Identifier: CC-BY-NC-SA-4.0 (see LICENSE).
#pragma once

#include <stdint.h>

namespace mc {

// A capped interval includes intentional pacing and up to one 1 ms timer tick of jitter.
inline bool ExceedsFrameBudget(float dtMs, uint32_t cap)
{
	return cap == 0u || (dtMs - 1.0f) * static_cast<float>(cap) > 1000.0f;
}

inline bool IsFrameSpike(float dtMs, float minMs, uint32_t targetHz)
{
	return dtMs >= minMs && ExceedsFrameBudget(dtMs, targetHz);
}

inline bool IsRenderSpike(float dtMs, uint32_t cap)
{
	return dtMs < 500.0f && IsFrameSpike(dtMs, 12.0f, cap);
}

inline bool IsReportHitch(float dtMs, float prevEma, uint32_t cap)
{
	const bool hard = dtMs >= 45.0f;
	const bool spike = dtMs >= 30.0f && prevEma > 0.5f && dtMs >= prevEma * 4.5f;
	return (hard || spike) && dtMs < 1500.0f && ExceedsFrameBudget(dtMs, cap);
}

} // namespace mc
