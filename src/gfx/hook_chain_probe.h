// Copyright (c) 2026 Softik Inquisitor (https://t.me/softik_inquisitor). SPDX-License-Identifier: CC-BY-NC-SA-4.0 (see LICENSE).
#pragma once

#include <stdint.h>

namespace mc::gfx {

// Who owns one link of a D3D9 detour chain (Present/Reset/EndScene), starting at the
// d3d9.dll implementation we patched.
enum class HookOwner : uint8_t {
	Game,       // d3d9.dll itself
	Own,        // our bottom-of-chain stub
	ThirdParty, // an ASI/overlay plugin
	Capture,    // OBS graphics-hook32, Discord, RTSS, Fraps, Dxtory, ...
};

// What the bridge should do with the whole chain.
enum class ChainVerdict : uint8_t {
	// No capture module in the chain: invoke it as usual.
	NotCapture,
	// The capture hook is the entry: it holds the swap chain of the real device and faults on the
	// proxy device (#Discord/OBS screen share crash), so it is skipped on purpose.
	CaptureHead,
	// A third-party hook sits in front and forwards into a capture hook. Skipping the chain to
	// protect the capture hook silently also drops the overlay, which is issue #173: with OBS
	// "game capture" the ASI menus stop opening, with "display capture" they work.
	CaptureBehindThirdParty,
};

inline const char *HookOwnerName(HookOwner owner)
{
	switch (owner) {
	case HookOwner::Game:       return "d3d9";
	case HookOwner::Own:        return "moderncore";
	case HookOwner::ThirdParty: return "plugin";
	case HookOwner::Capture:    return "capture";
	}
	return "unknown";
}

inline const char *ChainVerdictName(ChainVerdict verdict)
{
	switch (verdict) {
	case ChainVerdict::NotCapture:              return "none";
	case ChainVerdict::CaptureHead:             return "capture-head";
	case ChainVerdict::CaptureBehindThirdParty: return "capture-behind-plugin";
	}
	return "unknown";
}

// `hops` must start at the patched d3d9.dll implementation, so hop 0 is always Game. What matters
// is whether a third-party hook sits *in front of* the capture hook: only then does skipping the
// chain cost somebody their overlay.
inline ChainVerdict ClassifyHookChain(const HookOwner *hops, int count)
{
	if (!hops || count <= 0) return ChainVerdict::NotCapture;
	int firstCapture = -1, firstThirdParty = -1;
	for (int i = 0; i < count; ++i) {
		if (hops[i] == HookOwner::Capture && firstCapture < 0) firstCapture = i;
		if (hops[i] == HookOwner::ThirdParty && firstThirdParty < 0) firstThirdParty = i;
	}
	if (firstCapture < 0) return ChainVerdict::NotCapture;
	if (firstThirdParty < 0 || firstThirdParty > firstCapture) return ChainVerdict::CaptureHead;
	return ChainVerdict::CaptureBehindThirdParty;
}

// The first link the game did not put there: our own stub is skipped, d3d9.dll itself is not an
// interesting head. Returns HookOwner::Own when the chain is only ours.
inline HookOwner ChainHeadOwner(const HookOwner *hops, int count)
{
	if (!hops || count <= 0) return HookOwner::Own;
	for (int i = 0; i < count; ++i) {
		if (hops[i] != HookOwner::Own && hops[i] != HookOwner::Game) return hops[i];
	}
	return HookOwner::Own;
}

// A capture hook is only safe to skip when it is the entry (nothing in front of it can be lost).
// When a plugin forwards into it we still skip by default, because calling the plugin enters the
// capture hook anyway, but the caller must say so in the log instead of failing silently.
inline bool SkipsHookChain(ChainVerdict verdict)
{
	return verdict != ChainVerdict::NotCapture;
}

} // namespace mc::gfx
