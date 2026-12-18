// Copyright (c) 2026 Softik Inquisitor (https://t.me/softik_inquisitor). SPDX-License-Identifier: CC-BY-NC-SA-4.0 (see LICENSE).
#pragma comment(lib, "build/obj/moderncore_test.lib")
#pragma comment(lib, "delayimp.lib")
#pragma comment(lib, "user32.lib")
#pragma comment(lib, "gdi32.lib")
#pragma comment(lib, "kernel32.lib")
#pragma comment(lib, "advapi32.lib")
#pragma comment(lib, "shell32.lib")
#pragma comment(lib, "psapi.lib")
#pragma comment(lib, "winmm.lib")
#pragma comment(lib, "dxgi.lib")
#pragma comment(lib, "d3d11.lib")
#pragma comment(lib, "dxguid.lib")
#pragma comment(lib, "d3dcompiler.lib")
#pragma comment(lib, "winhttp.lib")
#include "input/raw_input_thread.h"
#include <atomic>
#include <cstdio>

namespace {
using mc::input::RawInputThread;
struct Fixture {
	friend void AcceptSyntheticPacket(Fixture, RawInputThread &);
};
template<auto LastGate, auto GateOk>
struct Access {
	friend void AcceptSyntheticPacket(Fixture, RawInputThread &input)
	{
		(input.*GateOk).store(true, std::memory_order_relaxed);
		(input.*LastGate).store(GetTickCount(), std::memory_order_relaxed);
		RAWINPUT packet{};
		packet.header.dwType = RIM_TYPEMOUSE;
		packet.data.mouse.usButtonFlags = RI_MOUSE_LEFT_BUTTON_DOWN;
		packet.data.mouse.lLastX = 1;
		packet.data.mouse.lLastY = -1;
		input.ObserveRawInputPacket(&packet);
	}
};
template struct Access<&RawInputThread::m_lastGateMs, &RawInputThread::m_cachedGateOk>;

std::atomic<bool> done{false};
DWORD WINAPI Producer(void *)
{
	auto &input = RawInputThread::Instance();
	for (int i = 0; i < 500000; ++i)
		AcceptSyntheticPacket(Fixture{}, input);
	done.store(true, std::memory_order_release);
	return 0;
}
}

int main()
{
	auto &input = RawInputThread::Instance();
	int32_t x = 0, y = 0;
	int64_t qpc = 0;
	AcceptSyntheticPacket(Fixture{}, input);
	AcceptSyntheticPacket(Fixture{}, input);
	if (!input.ConsumeClickWatermark(x, y, &qpc) || x != 1 || y != -1 || qpc <= 0 ||
	    input.ConsumeClickWatermark(x, y, &qpc)) return 2;
	HANDLE producer = CreateThread(nullptr, 0, Producer, nullptr, 0, nullptr);
	if (!producer) return 3;

	unsigned consumed = 0, repeats = 0, mixed = 0;
	int32_t lastX = x;
	int64_t lastTime = qpc;
	for (;;) {
		const bool finished = done.load(std::memory_order_acquire);
		if (input.ConsumeClickWatermark(x, y, &qpc)) {
			// Pending clicks may coalesce, but a later packet cannot be delivered twice.
			if (x <= lastX) ++repeats;
			if (x != -y || qpc < lastTime) ++mixed;
			lastX = x;
			lastTime = qpc;
			++consumed;
		} else if (finished) {
			break;
		} else {
			YieldProcessor();
		}
	}
	WaitForSingleObject(producer, INFINITE);
	CloseHandle(producer);
	printf("click_watermark consumed=%u repeats=%u mixed=%u\n", consumed, repeats, mixed);
	return !consumed || repeats || mixed;
}
