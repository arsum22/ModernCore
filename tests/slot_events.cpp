// Copyright (c) 2026 Softik Inquisitor (https://t.me/softik_inquisitor). SPDX-License-Identifier: CC-BY-NC-SA-4.0 (see LICENSE).
#include "gfx/slot_events.h"
#include <cstdio>

namespace {
bool Signalled(HANDLE event)
{
	return WaitForSingleObject(event, 0) == WAIT_OBJECT_0;
}

struct DeferredFrame {
	mc::gfx::SlotEvents<4> *slots;
	HANDLE submitted, start, release;
};

DWORD WINAPI RenderFrame(void *param)
{
	const auto &frame = *static_cast<DeferredFrame *>(param);
	if (WaitForSingleObject(frame.start, 5000) != WAIT_OBJECT_0) return 1;
	frame.slots->Complete(frame.submitted);
	if (WaitForSingleObject(frame.release, 5000) != WAIT_OBJECT_0) return 2;
	SetEvent(frame.slots->free[3]);
	return 0;
}

bool DelayedFrame(mc::gfx::SlotEvents<4> &slots)
{
	DeferredFrame frame{ &slots, slots.Begin(3, false), CreateEventW(nullptr, TRUE, FALSE, nullptr),
	                     CreateEventW(nullptr, TRUE, FALSE, nullptr) };
	if (!frame.start || !frame.release) return false;
	HANDLE thread = CreateThread(nullptr, 0, RenderFrame, &frame, 0, nullptr);
	if (!thread) return false;
	bool ok = !Signalled(frame.submitted) && !Signalled(slots.free[3]);
	SetEvent(frame.start);
	ok &= WaitForSingleObject(frame.submitted, 5000) == WAIT_OBJECT_0 && !Signalled(slots.free[3]);
	SetEvent(frame.release);
	WaitForSingleObject(thread, INFINITE);
	ok &= Signalled(slots.free[3]);
	CloseHandle(thread);
	CloseHandle(frame.start);
	CloseHandle(frame.release);
	return ok;
}

bool Check()
{
	mc::gfx::SlotEvents<4> slots{};
	if (!slots.Init()) return false;
	HANDLE sync = CreateEventW(nullptr, FALSE, FALSE, nullptr);
	if (!sync) return false;
	const HANDLE first = slots.Begin(0, false);
	if (!first || Signalled(first) || Signalled(slots.free[0])) return false;
	// The rendered frame is pinned for replay. No later frame can arrive until the submitter wakes.
	slots.Complete(first);
	if (!Signalled(first) || Signalled(slots.free[0]) || Signalled(sync)) return false;
	const HANDLE second = slots.Begin(1, false);
	if (Signalled(second)) return false;
	SetEvent(slots.free[0]);
	if (Signalled(second)) return false;
	slots.Complete(second);
	if (!Signalled(second) || Signalled(slots.free[1])) return false;
	const HANDLE reused = slots.Begin(0, false);
	if (Signalled(reused)) return false;
	SetEvent(slots.free[0]);
	if (Signalled(reused)) return false;
	slots.Complete(reused);
	if (!Signalled(reused)) return false;
	if (slots.Begin(2, true) || Signalled(slots.free[2])) return false;
	slots.Complete(nullptr);
	if (Signalled(slots.free[2])) return false;
	SetEvent(slots.free[2]);
	if (!Signalled(slots.free[2]) || Signalled(sync)) return false;
	if (!DelayedFrame(slots)) return false;
	CloseHandle(sync);
	slots.Shutdown();
	slots.Shutdown();
	return true;
}
}

int main()
{
	const bool ok = Check();
	std::printf("Synchronous submission can complete while replay retains its slot: %s\n", ok ? "PASS" : "FAIL");
	return ok ? 0 : 1;
}
