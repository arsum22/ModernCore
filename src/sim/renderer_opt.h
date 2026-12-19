// Copyright (c) 2026 Softik Inquisitor (https://t.me/softik_inquisitor). SPDX-License-Identifier: CC-BY-NC-SA-4.0 (see LICENSE).
#pragma once

#include <stdint.h>

namespace mc::sim {

// 0x554992 sends occluded entities through the ordinary queue even in a near or forward sector.
inline bool ShouldRequestSectorModel(bool nearOrFacing, bool loaded, bool occluded,
                                     uint8_t &loadingPriority, int32_t pending)
{
	if (nearOrFacing && (loaded || !occluded)) {
		if (!loaded) loadingPriority = 1u;
		return true;
	}
	return !loadingPriority || pending < 1;
}

// Replay needs a wider draw list, but a synchronous load can drain every speculative request.
template <typename Check>
inline bool InStreamingView(bool &wideScan, bool &widePhase, Check onScreen)
{
	const bool scan = wideScan, phase = widePhase;
	wideScan = widePhase = false;
	const bool visible = onScreen();
	wideScan = scan;
	widePhase = phase;
	return visible;
}

// Installs SSE2 CCamera::IsSphereVisible, FLA-safe fused CEntity::GetIsOnScreen,
// prefetched trig-free CRenderer::ScanSectorList / ScanBigBuildingList / SetupBigBuildingVisibility,
// and finger-indexed CLinkList<AlphaObjectInfo>::InsertSorted (0x733910).
void  InstallRendererOpt(bool retainedReady = true);
void  SetRendererOptWidePhase(bool active);
int   InstallRendererPreAndInsertOpt(uintptr_t modelInfoPtrs, bool unsignedId, void *insertSortedFn);
void *GrowAlphaLinkFreeList(void *listVoid);

} // namespace mc::sim
