// Copyright (c) 2026 Softik Inquisitor (https://t.me/softik_inquisitor). SPDX-License-Identifier: CC-BY-NC-SA-4.0 (see LICENSE).
#include "core/gta_addrs.h"

#include <cstdio>
#include <cstring>

namespace {
using namespace mc::gta;

constexpr bool ValidRanges()
{
	uint32_t cursor = kProfileImageBase;
	for (auto &r : kProfileRanges) {
		if (r.begin < cursor || r.begin >= r.end || r.entry > r.begin) return false;
		if (LocateSample(r.begin).range != &r || LocateSample(r.end - 1u).range != &r) return false;
		if (LocateSample(r.end).range == &r || LocateSample(r.end).bucketVa < r.end) return false;
		cursor = r.end;
	}
	return true;
}

static_assert(ValidRanges());
static_assert(IsProfileLayout(0x400000, 0x1177000, 0x427101CA));
static_assert(IsProfileLayout(0x400000, 0x1177000, 0x437101CA));
static_assert(!IsProfileLayout(0x400000, 0x1177000, 0x00000000));
static_assert(!IsProfileLayout(0x400000, 0x1176000, 0x437101CA));
static_assert(!IsProfileLayout(0x500000, 0x1177000, 0x437101CA));
static_assert(LocateSample(0x553A9F).bucketVa != LocateSample(0x553AA0).bucketVa);
static_assert(LocateSample(0x5535CA).bucketVa != LocateSample(0x5535CB).bucketVa);
static_assert(LocateSample(0x553A10).bucketVa == LocateSample(0x553A1A).bucketVa);
} // namespace

int main()
{
	int failures = 0;
	auto expect = [&](uint32_t va, const char *expected) {
		char symbol[96]{};
		if (const auto *r = mc::gta::LocateSample(va).range)
			sprintf_s(symbol, "%s+0x%X", r->name, va - r->entry);
		if (strcmp(symbol, expected) != 0) {
			printf("FAIL %08X got '%s' expected '%s'\n", va, symbol, expected);
			++failures;
		}
	};
	expect(0x5534B0, "CRenderer::AddEntityToRenderList+0x0");
	expect(0x553540, "CRenderer::SetupScanLists+0x0");
	expect(0x5535CB, "");
	expect(0x553600, "");
	expect(0x553A10, "CRenderer::RenderRoads+0x0");
	expect(0x553A9F, "CRenderer::RenderRoads+0x8F");
	expect(0x553AA0, "CRenderer::RenderEverythingBarRoads+0x0");
	expect(0x553F60, "CRenderer::SetupMapEntityVisibility+0x0");
	expect(0x554650, "CRenderer::SetupBigBuildingVisibility+0x0");
	expect(0x554840, "CRenderer::ScanSectorList+0x0");
	expect(0x554B10, "CRenderer::ScanBigBuildingList+0x0");
	expect(0x53EAD3, "Idle+0x1B3");
	expect(0x53EC0D, "");
	expect(0x5684A0, "CWorld::Process+0x0");
	expect(0x569660, "CWorld::FindGroundZForCoord+0x0");
	expect(0x58D490, "CHud::DrawAfterFade+0x0");
	expect(0x58FAE0, "CHud::Draw+0x0");
	expect(0x706F30, "");
	expect(0x708300, "CShadows::RenderStaticShadows+0x0");
	expect(0x70A960, "CShadows::RenderStoredShadows+0x0");
	expect(0x5534BB, "CRenderer::AddEntityToRenderList+0xB");
	printf("GTA profiler failures=%d\n", failures);
	return failures != 0;
}
