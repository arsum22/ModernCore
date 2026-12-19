// Copyright (c) 2026 Softik Inquisitor (https://t.me/softik_inquisitor). SPDX-License-Identifier: CC-BY-NC-SA-4.0 (see LICENSE).
#pragma once

#include <algorithm>
#include <cmath>
#include <stdint.h>

namespace mc::sim {

struct ReplayFrustum {
	float nearShellR = 0.0f;
	float guardSin = 0.0f;
	float nearPad = 0.0f;
	int   sectorRad = 0;

	void Update(uint32_t simHz, bool retained, bool replay, float sinH, float cosH)
	{
		if (!replay) {
			*this = {};
			return;
		}
		// Measured SimHz would feed the extra draw cost back into the next scan.
		const float hz = simHz ? static_cast<float>(simHz) : 100.0f;
		const float simMs = 1000.0f / (std::max)(hz, 10.0f);
		float t = (std::clamp)((simMs - 12.5f) / 17.5f, 0.0f, 1.0f);
		constexpr float kBaseGuard = 0.22f;
		constexpr float kGuardRange = 0.85f;
		const bool track = retained && std::isfinite(sinH) && std::isfinite(cosH);
		if (track && m_hasHeading) {
			// Replay can span the next camera publish plus live input (#63179). Two heading
			// chords bound that sweep at constant turn rate, including across +/-pi.
			const float dx = sinH - m_sinH, dy = cosH - m_cosH;
			const float sweep = 2.0f * sqrtf(dx * dx + dy * dy);
			t = (std::max)(t, (std::min)(1.0f, (sweep - kBaseGuard) / kGuardRange));
		}
		m_hasHeading = track;
		m_sinH = sinH;
		m_cosH = cosH;
		if (retained) {
			nearShellR = (t > 0.05f) ? (12.0f + 30.0f * t) : 8.0f;
			guardSin   = kBaseGuard + kGuardRange * t;
			nearPad    = 4.0f + 20.0f * t;
			sectorRad  = (t >= 0.45f) ? 1 : 0;
		} else {
			nearShellR = (t > 0.05f) ? (15.0f + 30.0f * t) : 0.0f;
			guardSin   = 0.18f + 0.47f * t;
			nearPad    = 4.0f + 11.0f * t;
			sectorRad  = (t >= 0.25f) ? 1 : 0;
		}
	}

	float ExpandedRadius(float radius, float forward) const
	{
		return radius + guardSin * (std::max)(forward, 0.0f) + nearPad;
	}

private:
	float m_sinH = 0.0f;
	float m_cosH = 0.0f;
	bool  m_hasHeading = false;
};

} // namespace mc::sim
