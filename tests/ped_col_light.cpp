// Standalone x86 test. From the repo root in an MSVC Native Tools prompt, run
// cl /std:c++20 /EHsc /O2 /W4 /WX /DNOMINMAX /Isrc tests\ped_col_light.cpp && ped_col_light.exe
#ifdef NDEBUG
#error This test requires assertions
#endif
#include "sim/ped_col_light.h"

#include <cassert>
#include <cmath>
#include <cstdio>
#include <initializer_list>

using mc::sim::IsPedColLightingBaked;
using mc::sim::NextPedContactBrightness;

namespace {

constexpr uint8_t kRails = 0x0Cu; // Ocean Docks rails: day 12, night 0 (read from the live colpoint)
constexpr uint8_t kFloor = 0x9Cu; // floor next to them: night 9 matches the measured ~0.30 at night (day assumed)
constexpr float   kNight = 1.0f;  // CTimeCycle dnBalance at 00:52
constexpr float   kDay   = 0.0f;

bool Near(float a, float b) { return std::fabs(a - b) < 1e-4f; }

// Walk from the floor onto the rails and stand there, like the in-game repro.
float StandOnRails(bool fixOn, float blend, int ticks)
{
	float b = NextPedContactBrightness(0.0f, kFloor, kNight, 1.0f, fixOn);
	assert(Near(b, 0.30f));
	for (int i = 0; i < ticks; ++i) b = NextPedContactBrightness(b, kRails, kNight, blend, fixOn);
	return b;
}

} // namespace

int main()
{
	// Rule: a zero day or night half was never baked.
	static_assert(!IsPedColLightingBaked(0x00u));
	static_assert(!IsPedColLightingBaked(kRails));
	static_assert(!IsPedColLightingBaked(0xC0u));
	static_assert(IsPedColLightingBaked(kFloor));
	static_assert(IsPedColLightingBaked(0x11u));
	static_assert(IsPedColLightingBaked(0xFFu));

	// Red: stock game math drops the ped to 0 on the rails at night (direct path) and towards 0 when smoothed.
	assert(Near(StandOnRails(false, 1.0f, 1), 0.0f));
	assert(StandOnRails(false, 0.05f, 200) < 0.01f);

	// Green: the fix keeps the floor brightness on both paths.
	assert(Near(StandOnRails(true, 1.0f, 1), 0.30f));
	assert(Near(StandOnRails(true, 0.05f, 200), 0.30f));

	// Fully baked surfaces are untouched by the fix, day and night.
	for (int v = 0; v < 256; ++v) {
		const auto lit = static_cast<uint8_t>(v);
		if (!IsPedColLightingBaked(lit)) continue;
		for (const float dn : { kDay, 0.5f, kNight })
			assert(Near(NextPedContactBrightness(0.2f, lit, dn, 0.3f, true), NextPedContactBrightness(0.2f, lit, dn, 0.3f, false)));
	}

	std::puts("ped_col_light: PASS");
	return 0;
}
