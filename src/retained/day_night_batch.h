// Copyright (c) 2026 Softik Inquisitor (https://t.me/softik_inquisitor). SPDX-License-Identifier: CC-BY-NC-SA-4.0 (see LICENSE).
#pragma once

namespace mc::retained {

// [SimThread] One frame constant serves every day/night mesh in a rigid batch.
class DayNightBatch {
	float m_balance = -1.0f;

public:
	bool NeedsFlush(float balance) const { return m_balance >= 0.0f && m_balance != balance; }
	void Capture(float balance) { m_balance = balance; }
	float ForFlush(float current) const { return m_balance >= 0.0f ? m_balance : current; }
};

} // namespace mc::retained
