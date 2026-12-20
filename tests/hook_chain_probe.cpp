// Copyright (c) 2026 Softik Inquisitor. SPDX-License-Identifier: CC-BY-NC-SA-4.0 (see LICENSE).
#include <cstdio>
#include "gfx/hook_chain_probe.h"

using mc::gfx::ChainHeadOwner;
using mc::gfx::ChainVerdict;
using mc::gfx::ClassifyHookChain;
using mc::gfx::HookOwner;
using mc::gfx::SkipsHookChain;

static int failures;
static void Check(bool value, const char *message)
{
	if (!value) { ++failures; printf("FAIL %s\n", message); }
}

static ChainVerdict Classify(HookOwner a)
{
	const HookOwner hops[] = { a };
	return ClassifyHookChain(hops, 1);
}

static ChainVerdict Classify(HookOwner a, HookOwner b)
{
	const HookOwner hops[] = { a, b };
	return ClassifyHookChain(hops, 2);
}

static ChainVerdict Classify(HookOwner a, HookOwner b, HookOwner c)
{
	const HookOwner hops[] = { a, b, c };
	return ClassifyHookChain(hops, 3);
}

int main()
{
	// No capture module anywhere: the chain is invoked exactly as before.
	Check(Classify(HookOwner::Game) == ChainVerdict::NotCapture, "a plain d3d9 entry is not a capture hook");
	Check(Classify(HookOwner::Game, HookOwner::ThirdParty) == ChainVerdict::NotCapture,
	      "a plugin hook without capture modules must still be invoked");
	Check(Classify(HookOwner::Game, HookOwner::Own) == ChainVerdict::NotCapture,
	      "our own stub alone is not a capture chain");
	Check(!SkipsHookChain(Classify(HookOwner::Game, HookOwner::ThirdParty)),
	      "non-capture chains must not be skipped");

	// Degenerate input from the probe must not classify as capture.
	Check(ClassifyHookChain(nullptr, 3) == ChainVerdict::NotCapture, "no hops means no capture");
	Check(ClassifyHookChain(nullptr, 0) == ChainVerdict::NotCapture, "empty chain means no capture");
	{
		const HookOwner hops[] = { HookOwner::Game };
		Check(ClassifyHookChain(hops, -2) == ChainVerdict::NotCapture, "negative hop count must be ignored");
	}

	// Capture owns the entry: nothing in front of it can be lost, skipping is the old behaviour and
	// keeps the Discord/OBS screen-share crash fix.
	Check(Classify(HookOwner::Capture) == ChainVerdict::CaptureHead, "a capture entry is capture-head");
	Check(Classify(HookOwner::Game, HookOwner::Capture) == ChainVerdict::CaptureHead,
	      "capture right behind d3d9 owns the entry");
	Check(SkipsHookChain(Classify(HookOwner::Game, HookOwner::Capture)), "capture-head chains stay skipped");

	// Issue #173: a plugin hooked later, so it forwards *into* the capture hook. Skipping here also
	// drops the plugin's overlay, and that has to be reported instead of failing silently.
	Check(Classify(HookOwner::Game, HookOwner::ThirdParty, HookOwner::Capture) ==
	          ChainVerdict::CaptureBehindThirdParty,
	      "a plugin in front of a capture hook must be reported, not silently dropped");
	Check(SkipsHookChain(Classify(HookOwner::Game, HookOwner::ThirdParty, HookOwner::Capture)),
	      "the capture hook is still not called from the proxy device");
	Check(Classify(HookOwner::Game, HookOwner::Own, HookOwner::Capture) == ChainVerdict::CaptureHead,
	      "our own stub is not a third-party plugin");

	// Order matters: capture first, plugin behind it, is still the plain capture case.
	Check(Classify(HookOwner::Game, HookOwner::Capture, HookOwner::ThirdParty) == ChainVerdict::CaptureHead,
	      "a plugin behind the capture hook is never reached anyway");

	Check(ChainHeadOwner(nullptr, 0) == HookOwner::Own, "an absent chain has no interesting head");
	{
		const HookOwner hops[] = { HookOwner::Game, HookOwner::Own, HookOwner::ThirdParty, HookOwner::Capture };
		Check(ChainHeadOwner(hops, 4) == HookOwner::ThirdParty, "the head is the first foreign hook");
	}

	return failures ? 1 : 0;
}
