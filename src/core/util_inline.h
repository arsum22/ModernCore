// Copyright (c) 2026 Softik Inquisitor (https://t.me/softik_inquisitor). SPDX-License-Identifier: CC-BY-NC-SA-4.0 (see LICENSE).
#pragma once

#include <stdint.h>
#include <string.h>
#include <windows.h>

namespace mc {

inline int64_t QpcNow() noexcept
{
	LARGE_INTEGER li{};
	QueryPerformanceCounter(&li);
	return li.QuadPart;
}

inline uint32_t FloatBits(float f) noexcept
{
	uint32_t u = 0u;
	memcpy(&u, &f, sizeof(u));
	return u;
}

} // namespace mc
