// Copyright (c) 2026 Softik Inquisitor (https://t.me/softik_inquisitor). SPDX-License-Identifier: CC-BY-NC-SA-4.0 (see LICENSE).
// Regression test for Issue #242 (packed PE IAT runaway scan) and #243 (Amazing Online UI SimHz ceiling).
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <cstdarg>
#include <cstdint>
#include <cstdio>

#include "core/pe_iat_bounds.h"
#include "sim/decoupled_loop.h"

namespace {

int g_fails = 0;

void Check(bool cond, const char *fmt, ...)
{
	if (!cond) {
		++g_fails;
		va_list ap;
		va_start(ap, fmt);
		fprintf(stderr, "[FAIL] ");
		vfprintf(stderr, fmt, ap);
		fprintf(stderr, "\n");
		va_end(ap);
	}
}

void TestPeImportDirBounds()
{
	// Normal import directory: 20 descriptors (400 bytes) inside an 85 MB module (like aggmain.asi on disk).
	const auto normal = mc::ComputePeImportDirBounds(0x0536F000u, 0x02B92E40u, 0x1A4u);
	Check(normal.valid, "Valid import directory must be accepted");
	Check(normal.maxDescriptors == (0x1A4u / 20u), "Descriptor count must be bounded by impDir.Size (got %u)",
	      normal.maxDescriptors);

	// Repurposed / huge dirSize must never exceed kPeMaxImportDescriptors or imageSize - dirRva.
	const auto huge = mc::ComputePeImportDirBounds(0x0536F000u, 0x02B92E40u, 0x02000000u);
	Check(huge.valid && huge.maxDescriptors == mc::kPeMaxImportDescriptors,
	      "Huge dirSize must cap at kPeMaxImportDescriptors (got %u)", huge.maxDescriptors);

	// dirSize exceeding remaining image bytes must clamp to remaining bytes.
	const auto tail = mc::ComputePeImportDirBounds(0x2000u, 0x1FC0u, 0x400u);
	Check(tail.valid && tail.maxDescriptors == 3u,
	      "Tail import directory must clamp to imageSize - dirRva (got %u)", tail.maxDescriptors);

	// Out-of-bounds, empty, or tiny directory rejected cleanly.
	Check(!mc::ComputePeImportDirBounds(0x2000u, 0x2000u, 0x40u).valid, "dirRva == imageSize must fail");
	Check(!mc::ComputePeImportDirBounds(0x2000u, 0x3000u, 0x40u).valid, "dirRva > imageSize must fail");
	Check(!mc::ComputePeImportDirBounds(0x2000u, 0x1FF0u, 0x40u).valid, "dirRva too close to end must fail");
	Check(!mc::ComputePeImportDirBounds(0x2000u, 0u, 0x40u).valid, "dirRva == 0 must fail");
	Check(!mc::ComputePeImportDirBounds(0u, 0x100u, 0x40u).valid, "imageSize == 0 must fail");

	// RVA range helper overflow and boundary checks.
	Check(mc::PeRvaRangeValid(0x1000u, 0xFF0u, 0x10u), "Exact end-of-image range must pass");
	Check(!mc::PeRvaRangeValid(0x1000u, 0xFF1u, 0x10u), "1 byte past end-of-image must fail");
	Check(!mc::PeRvaRangeValid(0x1000u, 0xFFFFFFFFu, 0x10u), "Wraparound RVA must fail");
	Check(!mc::PeRvaRangeValid(0x1000u, 0x100u, 0u), "Zero-length range must fail");
	Check(!mc::PeRvaRangeValid(0x1000u, 0u, 4u), "Zero RVA must fail");
}

void TestUiBoostSimHzAmazingCap()
{
	// Amazing Online must never boost SimHz above 100 Hz during UI/CEF/cursor states (#243):
	// jumping 100 -> 200.2 Hz while running on foot in interiors triggered server-side AC kicks.
	Check(mc::sim::ComputeUiBoostSimHz(240u, 240u, true) == 100u, "Amazing 240Hz monitor caps UI SimHz at 100");
	Check(mc::sim::ComputeUiBoostSimHz(360u, 0u, true) == 100u, "Amazing 360Hz uncapped caps UI SimHz at 100");
	Check(mc::sim::ComputeUiBoostSimHz(180u, 0u, true) == 100u, "Amazing 180Hz monitor caps UI SimHz at 100");
	Check(mc::sim::ComputeUiBoostSimHz(240u, 60u, true) == 60u, "Amazing MaxFps=60 respected");
	Check(mc::sim::ComputeUiBoostSimHz(60u, 0u, true) == 100u, "Amazing 60Hz monitor keeps 100Hz floor");

	// Non-Amazing keeps 240 Hz UI boost ceiling.
	Check(mc::sim::ComputeUiBoostSimHz(240u, 240u, false) == 240u, "SA-MP 240Hz keeps 240Hz UI boost");
	Check(mc::sim::ComputeUiBoostSimHz(360u, 0u, false) == 240u, "SA-MP 360Hz caps UI boost at 240Hz");
	Check(mc::sim::ComputeUiBoostSimHz(144u, 120u, false) == 120u, "SA-MP MaxFps=120 respected");
}

} // namespace

int main()
{
	TestPeImportDirBounds();
	TestUiBoostSimHzAmazingCap();
	if (g_fails > 0) {
		fprintf(stderr, "pe_iat_bounds_regression: %d FAILED\n", g_fails);
		return 1;
	}
	printf("pe_iat_bounds_regression: OK\n");
	return 0;
}
