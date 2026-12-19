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

// GTA SA 1.0 US CEntity::m_pRwObject and CBaseModelInfo::m_pRwObject. An uninstanced
// model can still be rendered immediately if its shared geometry is already resident.
inline bool ReplayEntityResident(const uint8_t *entity, int id, void *const *models, int32_t count, const void *activeTable)
{
	if (*reinterpret_cast<void *const *>(entity + 0x18)) return true;
	// The capacity probe and sector scan read different instructions, which can be patched independently.
	if (!models || models != activeTable || id < 0 || id == 0xFFFF || id >= count) return false;
	const auto *mi = static_cast<const uint8_t *>(models[id]);
	return reinterpret_cast<uintptr_t>(mi) >= 0x10000u && *reinterpret_cast<void *const *>(mi + 0x1C);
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
