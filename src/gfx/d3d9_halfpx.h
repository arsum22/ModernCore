// Copyright (c) 2026 Softik Inquisitor (https://t.me/softik_inquisitor). SPDX-License-Identifier: CC-BY-NC-SA-4.0 (see LICENSE).
#pragma once
#include <d3d9.h>
#include <stdint.h>

namespace mc::gfx {

// FfpVsDrawCB.flags.x bit: VsFfp3D applies the D3D9 -> D3D11 half-pixel offset (kStateNoDepthHalfPx in HLSL).
constexpr uint32_t kFfpFlagNoDepthHalfPx = 1u << 13;

// Shared edges must land on the same sample grid in FFP and transpiled shaders.
inline bool UsesD3D9HalfPxOffset(bool hasDsv, uint32_t zEnable, uint32_t zFunc)
{
	return !(hasDsv && zEnable != 0u && zFunc != D3DCMP_ALWAYS);
}

} // namespace mc::gfx
