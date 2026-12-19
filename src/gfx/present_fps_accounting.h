// Copyright (c) 2026 Softik Inquisitor (https://t.me/softik_inquisitor). SPDX-License-Identifier: CC-BY-NC-SA-4.0 (see LICENSE).
#pragma once

#include <winerror.h>
#include <stdint.h>

namespace mc::gfx {

inline bool IsSubmittedPresent(HRESULT result)
{
	// DXGI_STATUS_OCCLUDED is a successful HRESULT, but DXGI did not accept a visible frame.
	return result == S_OK;
}

struct PresentFpsAccounting {
	uint32_t attempts = 0;
	uint32_t submitted = 0;
	uint32_t tearing = 0, synced = 0, retried = 0;
	int64_t lastSubmittedQpc = 0;

	void RecordMode(HRESULT result, uint32_t syncInterval, bool allowTearing, bool retry)
	{
		if (!IsSubmittedPresent(result)) return;
		tearing += allowTearing;
		synced += syncInterval != 0;
		retried += retry;
	}

	bool IsFirstSubmission(HRESULT result) const
	{
		return lastSubmittedQpc == 0 && IsSubmittedPresent(result);
	}

	int64_t Record(HRESULT result, int64_t nowQpc)
	{
		++attempts;
		if (!IsSubmittedPresent(result)) return 0;
		++submitted;
		const int64_t interval = lastSubmittedQpc > 0 ? nowQpc - lastSubmittedQpc : 0;
		lastSubmittedQpc = nowQpc;
		return interval;
	}

	void ResetWindow()
	{
		attempts = 0;
		submitted = 0;
		tearing = synced = retried = 0;
	}
};

} // namespace mc::gfx
