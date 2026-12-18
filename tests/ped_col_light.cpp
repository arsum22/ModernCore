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

using mc::sim::RepairRailLighting;

namespace {

constexpr uint8_t kRails = 0x0Cu; // Ocean Docks rails: day 12, night 0 (read from the live colpoint)
constexpr uint8_t kFloor = 0x9Cu; // floor next to them: night 9 matches the measured ~0.30 at night (day assumed)
constexpr float   kNight = 1.0f;  // CTimeCycle dnBalance at 00:52
constexpr float   kDay   = 0.0f;

bool Near(float a, float b) { return std::fabs(a - b) < 1e-4f; }

float NextPedContactBrightness(float prev, uint8_t lighting, float dnBalance, float blend, bool fixOn)
{
	if (fixOn) lighting = RepairRailLighting(178, lighting, prev);
	const float day   = static_cast<float>(lighting & 0x0Fu) * (1.0f / 30.0f);
	const float night = static_cast<float>(lighting >> 4u) * (1.0f / 30.0f);
	const float lit   = day * (1.0f - dnBalance) + night * dnBalance;
	return prev * (1.0f - blend) + lit * blend;
}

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
	assert(RepairRailLighting(178, 0x00, 0.3f) == 0x00);
	assert(RepairRailLighting(178, kRails, 0.3f) == kFloor);
	assert(RepairRailLighting(178, kRails, 0.0f) == kRails);
	assert(RepairRailLighting(178, kRails, NAN) == kRails);
	assert(RepairRailLighting(178, kRails, INFINITY) == kRails);
	assert(RepairRailLighting(178, 0xC0, 0.3f) == 0xC0);
	assert(RepairRailLighting(178, kFloor, 0.4f) == kFloor);
	assert(RepairRailLighting(178, 0x11, 0.3f) == 0x11);
	assert(RepairRailLighting(178, 0xFF, 0.3f) == 0xFF);
	assert(Near(NextPedContactBrightness(0.3f, kRails, kDay, 1.0f, true), 0.4f));

	// Red: stock game math drops the ped to 0 on the rails at night (direct path) and towards 0 when smoothed.
	assert(Near(StandOnRails(false, 1.0f, 1), 0.0f));
	assert(StandOnRails(false, 0.05f, 200) < 0.01f);

	// Green: the fix keeps the floor brightness on both paths.
	assert(Near(StandOnRails(true, 1.0f, 1), 0.30f));
	assert(Near(StandOnRails(true, 0.05f, 200), 0.30f));

	// Fully baked surfaces are untouched by the fix, day and night.
	for (int v = 0; v < 256; ++v) {
		const auto lit = static_cast<uint8_t>(v);
		if (!(lit & 0x0f) || !(lit & 0xf0)) continue;
		for (const float dn : { kDay, 0.5f, kNight })
			assert(Near(NextPedContactBrightness(0.2f, lit, dn, 0.3f, true), NextPedContactBrightness(0.2f, lit, dn, 0.3f, false)));
	}

	// The same byte occurs on non-rail surfaces. Missing night data cannot erase a valid day channel.
	auto sample = [](uint8_t material, uint8_t packed, float dn, float blend) {
		return NextPedContactBrightness(0.30f, RepairRailLighting(material, packed, 0.30f), dn, blend, false);
	};
	int errors = 0;
	for (float blend : {1.0f, 0.05f}) {
		for (uint8_t mat : {uint8_t(0), uint8_t(6), uint8_t(178)}) {
			for (int v = 0; v < 256; ++v) {
				const auto packed = static_cast<uint8_t>(v);
				for (float dn : {0.0f, 0.5f, 1.0f}) {
					const auto stock = NextPedContactBrightness(0.30f, packed, dn, blend, false);
					const bool missingNight = mat == 178u && packed != 0u && packed < 16u;
					const auto expected = missingNight ? stock + 0.30f * dn * blend : stock;
					if (!Near(sample(mat, packed, dn, blend), expected)) ++errors;
				}
			}
		}
	}
	std::printf("Ped lighting reference mismatches = %d\n", errors);
	if (errors) return 1;
	std::puts("ped_col_light: PASS");
	return 0;
}
