// Copyright (c) 2026 Softik Inquisitor (https://t.me/softik_inquisitor). SPDX-License-Identifier: CC-BY-NC-SA-4.0.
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
#include "core/sentinel.h"
#include "gfx/d3d11_device9.h"
#include <cstdio>

using namespace mc::gfx;

namespace {
using Device = ProxyD3D11Device9;
struct Fixture { friend bool Test(Fixture, Device &); };

unsigned Refill()
{
	RawByteBufTrim();
	const auto before = mc::SentinelQueryFreeVaMB();
	uint8_t *copies[8]{};
	for (auto &p : copies) {
		p = RawByteBufAlloc(8u << 20);
		if (!p) return UINT_MAX;
	}
	for (auto *p : copies) RawByteBufRecycle(p, 8u << 20);
	const auto after = mc::SentinelQueryFreeVaMB();
	RawByteBufTrim();
	return before > after ? before - after : 0;
}

template<auto Presenter, auto Dev, auto Slots, auto Frame>
struct Access {
	friend bool Test(Fixture, Device &d)
	{
		auto &p = d.*Presenter;
		auto &gpu = p.*Dev;
		if (FAILED(D3D11CreateDevice(nullptr, D3D_DRIVER_TYPE_WARP, nullptr, 0, nullptr, 0,
		                             D3D11_SDK_VERSION, &gpu, nullptr, nullptr))) return false;
		auto sample = [&](unsigned frame) {
			for (auto &slot : p.*Slots) slot.store(true);
			(d.*Frame).store(frame);
			return SUCCEEDED(d.Present(nullptr, nullptr, nullptr, nullptr));
		};
		void *ranges[256]{};
		unsigned count = 0;
		while (mc::SentinelQueryFreeVaMB() > 245 && count < _countof(ranges)) {
			auto *ptr = VirtualAlloc(nullptr, 16u << 20, MEM_RESERVE, PAGE_NOACCESS);
			if (!ptr) break;
			ranges[count++] = ptr;
		}
		const unsigned low = mc::SentinelQueryFreeVaMB();
		bool ok = low && low < 260 && sample(127);
		const auto first = Refill();
		ok &= sample(255);
		const auto second = Refill();
		while (count) VirtualFree(ranges[--count], 0, MEM_RELEASE);
		ok &= sample(383);
		const auto recovered = Refill();
		printf("lowVA=%u MB retainedMB after trim=%u cooldown=%u recovered=%u\n", low, first, second, recovered);
		return ok && first <= 10 && second <= 10 && recovered >= 60 && recovered != UINT_MAX;
	}
};
template struct Access<&Device::m_presenter, &D3D11Presenter::m_dev, &D3D11Presenter::m_slotFree, &Device::m_frameId>;
}

int main()
{
	auto *d = new Device(nullptr, nullptr, {}, 0, D3DDEVTYPE_HAL, 0);
	const bool ok = Test(Fixture{}, *d);
	d->Release();
	return ok ? 0 : 1;
}
