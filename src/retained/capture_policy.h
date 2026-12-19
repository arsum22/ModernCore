// Copyright (c) 2026 Softik Inquisitor (https://t.me/softik_inquisitor). SPDX-License-Identifier: CC-BY-NC-SA-4.0 (see LICENSE).
#pragma once

#include "../core/sentinel.h"
#include "../core/rw_types.h"

namespace mc::retained {

// Hook installation is decoupled from RetainedStatic / RetainedDynamic / RetainedIm3D toggles:
// even when all Retained batching is disabled (pure passthrough), leaf/skin/vehicle/clump/Im3D/HUD/radar
// hooks MUST still install so MotionTracker, PedAttachLock, World2D anchors, radar rotation, HUD
// suppression, and runtime `/mc retained` toggling all function cleanly at SimHz > 1:1.
inline bool ShouldInstallLeafCaptureHooks(bool devRetainedReady, DegradeLevel level, bool isGta10Us)
{
	return devRetainedReady && level >= DegradeLevel::kL3CoupledRetained && isGta10Us;
}

inline bool ShouldInstallDynamicEntityHooks(bool devRetainedReady, DegradeLevel level, bool isGta10Us)
{
	return ShouldInstallLeafCaptureHooks(devRetainedReady, level, isGta10Us);
}

inline bool ShouldInstallIm3DHooks(bool isGta10Us, DegradeLevel level)
{
	return isGta10Us && level >= DegradeLevel::kL3CoupledRetained;
}

inline bool ShouldCaptureBuildingStatic(bool retainedStatic, DegradeLevel level)
{
	return retainedStatic && level >= DegradeLevel::kL3CoupledRetained;
}

inline void FinishRigidCapture(const rw::RpAtomic &atomic, bool isDn)
{
	// The retained upload never updates RenderWare's own vertex buffer.
	auto &geom = *atomic.geometry;
	const bool native = isDn && (geom.repEntry || atomic.repEntry);
	geom.lockedSinceLastInst = native ? (geom.lockedSinceLastInst & rw::kPrelightLock) : 0u;
}

inline bool ShouldCaptureDynamicRigid(bool retainedStatic, bool retainedDynamic, DegradeLevel level)
{
	return retainedStatic && retainedDynamic && level >= DegradeLevel::kL3CoupledRetained;
}

inline bool ShouldCaptureSkinnedPed(bool retainedDynamic, DegradeLevel level)
{
	return retainedDynamic && level >= DegradeLevel::kL3CoupledRetained;
}

inline bool ShouldCaptureIm3D(bool retainedIm3D, DegradeLevel level)
{
	return retainedIm3D && level >= DegradeLevel::kL3CoupledRetained;
}

} // namespace mc::retained
