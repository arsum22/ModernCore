// Copyright (c) 2026 Softik Inquisitor (https://t.me/softik_inquisitor). SPDX-License-Identifier: CC-BY-NC-SA-4.0 (see LICENSE).
#pragma once

#include <stdint.h>

namespace mc::gfx {

enum class StretchTransferMode : uint8_t {
	kCopySubresource = 0,
	kResolveDirect,
	kResolveThenBlit,
	kResolveThenCopy,
	kShaderBlit,
};

// Pure D3D11 StretchRect dispatch classifier covering MSAA->1x resolve (1:1 or scaled/rect),
// 1x->MSAA shader blit (CopySubresourceRegion silently drops mismatched sample counts),
// and same-sample copy vs shader blit.
inline StretchTransferMode ClassifyStretchTransfer(
	uint32_t srcSamples, uint32_t dstSamples,
	uint32_t srcW, uint32_t srcH, uint32_t dstW, uint32_t dstH,
	int32_t sw, int32_t sh, int32_t dw, int32_t dh,
	bool hasSrcRect, bool hasDstRect, bool sameFormat, bool forceBlit, bool hasDstRtv)
{
	const bool scaled = (sw != dw) || (sh != dh);
	if (srcSamples > 1u && dstSamples == 1u) {
		if (!scaled && !hasSrcRect && !hasDstRect && !forceBlit &&
		    srcW == dstW && srcH == dstH && sameFormat) {
			return StretchTransferMode::kResolveDirect;
		}
		if (hasDstRtv && (scaled || forceBlit || !sameFormat))
			return StretchTransferMode::kResolveThenBlit;
		if (!scaled && sameFormat)
			return StretchTransferMode::kResolveThenCopy;
		return hasDstRtv ? StretchTransferMode::kResolveThenBlit : StretchTransferMode::kResolveThenCopy;
	}
	if (srcSamples == 1u && dstSamples > 1u) {
		return StretchTransferMode::kShaderBlit;
	}
	if (scaled || forceBlit || !sameFormat)
		return StretchTransferMode::kShaderBlit;
	return StretchTransferMode::kCopySubresource;
}

struct StretchLivenessNode {
	uint32_t    cmdOff   = 0u;
	const void *srcTex   = nullptr;
	const void *dstTex   = nullptr;
	bool        scaled   = false;
	bool        live     = false;
	bool        liveAny  = false;
};

// Propagates StretchRect liveness backwards along chained downscales (e.g. MAIN -> 960x540 -> 480x270)
// BEFORE collecting liveStretchOffs & replayBindsMainAsSrv so Replay never drops upstream blur sources.
inline void PropagateStretchLiveness(
	StretchLivenessNode *nodes, uint32_t count, const void *mainColorRes,
	uint32_t *outLiveOffs, uint32_t maxLiveOffs, uint32_t &outLiveCount,
	uint32_t *outDeadOffs, uint32_t maxDeadOffs, uint32_t &outDeadCount,
	bool &outReplayBindsMainAsSrv, bool &outBindsMainAsSrv)
{
	outLiveCount = 0u;
	outDeadCount = 0u;
	if (!nodes || count == 0u) return;

	// Step 1: Backward chain propagation first (dstTex -> upstream srcTex).
	for (int i = static_cast<int>(count) - 1; i >= 0; --i) {
		if (nodes[i].live) nodes[i].liveAny = true;
		if (!nodes[i].liveAny) continue;
		for (int j = i - 1; j >= 0; --j) {
			if (nodes[j].dstTex == nodes[i].srcTex) {
				nodes[j].liveAny = true;
				if (nodes[i].live) nodes[j].live = true;
				break;
			}
		}
	}

	// Step 2: Emit live/dead stretch lists and MAIN SRV dependency flags in command order.
	for (uint32_t i = 0u; i < count; ++i) {
		if (nodes[i].live) {
			if (outLiveOffs && outLiveCount < maxLiveOffs)
				outLiveOffs[outLiveCount++] = nodes[i].cmdOff;
			if (mainColorRes && nodes[i].srcTex == mainColorRes && nodes[i].scaled)
				outReplayBindsMainAsSrv = true;
		}
		if (nodes[i].liveAny && mainColorRes && nodes[i].srcTex == mainColorRes && nodes[i].scaled)
			outBindsMainAsSrv = true;
		if (!nodes[i].liveAny && mainColorRes && nodes[i].srcTex == mainColorRes &&
		    nodes[i].dstTex && nodes[i].dstTex != mainColorRes && outDeadOffs && outDeadCount < maxDeadOffs) {
			outDeadOffs[outDeadCount++] = nodes[i].cmdOff;
		}
	}
}

} // namespace mc::gfx
