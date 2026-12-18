// Copyright (c) 2026 Softik Inquisitor (https://t.me/softik_inquisitor). SPDX-License-Identifier: CC-BY-NC-SA-4.0 (see LICENSE).
#include <cstdio>
#include "sim/replay_frustum.h"

namespace {
mc::sim::ReplayFrustum g_wide;
constexpr float kRad = 3.14159265f / 180.0f;
int g_failures = 0;

void Check(bool ok, const char *reason)
{
	if (!ok) {
		fprintf(stderr, "[FAIL] #21 %s\n", reason);
		++g_failures;
	}
}

void Scan(float yaw, uint32_t simHz = 100, bool retained = true, bool replay = true)
{
	g_wide.Update(simHz, retained, replay, sinf(yaw * kRad), cosf(yaw * kRad));
}

bool CoversBuilding(float bearing)
{
	// A 10 m wide facade on the live view axis, 80 m from the capture camera, 70 degree FOV.
	const float forward = 80.0f * cosf(bearing * kRad);
	const float side = 80.0f * sinf(fabsf(bearing) * kRad);
	const float planeDistance = side * cosf(35.0f * kRad) - forward * sinf(35.0f * kRad);
	return planeDistance <= g_wide.ExpandedRadius(5.0f, forward);
}
}

int main()
{
	// Arizona #63179, frames 382995-382996. Replay still draws 382996 after the next camera publish.
	Scan(-101.70f);
	Check(g_wide.sectorRad == 0 && !CoversBuilding(60.83f), "initial capture must stay narrow");
	Scan(-81.78f);
	Check(CoversBuilding(-20.95f - (-81.78f)), "CPU rejected a building centered in Replay at +60.83 degrees");
	Check(g_wide.sectorRad == 1, "turn must include adjacent sectors");
	Scan(-81.78f);
	Check(g_wide.sectorRad == 0 && !CoversBuilding(60.83f), "stationary camera kept the turn expansion");
	Scan(-101.70f);
	Check(CoversBuilding(-60.83f), "opposite turn rejected the same building");
	Scan(-36.44f);
	Scan(72.40f);
	Check(g_wide.sectorRad == 1 && g_wide.nearShellR == 42.0f && g_wide.nearPad == 24.0f,
	      "108.84 degree turn exceeded the existing low-frequency budget");
	Scan(179.0f);
	Scan(-179.0f);
	Check(g_wide.sectorRad == 0 && !CoversBuilding(60.83f), "heading wrap looked like a full turn");
	Scan(0.0f, 100, true, false);
	Check(g_wide.sectorRad == 0 && !CoversBuilding(60.83f), "1:1 rendering should not expand for turns");
	Scan(120.0f, 100, false);
	Scan(-20.0f, 100, false);
	Check(g_wide.sectorRad == 0 && g_wide.nearShellR == 0.0f, "passthrough should retain its narrow guard");
	Scan(100.0f);
	Check(g_wide.sectorRad == 0, "passthrough left a stale heading");
	g_wide = {};
	Check(g_wide.nearShellR == 0 && g_wide.guardSin == 0 && g_wide.sectorRad == 0, "interpolation disabled");
	Scan(-20.0f);
	Check(g_wide.sectorRad == 0, "stale turn after interpolation resumed");
	Scan(-20.0f, 30);
	Check(g_wide.sectorRad == 1 && g_wide.nearShellR == 42.0f, "low SimHz lost its existing guard");
	if (g_failures) return 1;
	printf("replay_frustum: PASS\n");
	return 0;
}
