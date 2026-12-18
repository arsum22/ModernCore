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
#include "gfx/d3d11_device9.h"
#include <cstdio>

namespace {
using namespace mc::gfx;
enum class Fault { Before, During, After, None };
Fault phase{};
int calls;
HRESULT observed;

struct Removed {
	HRESULT GetDeviceRemovedReason() { return DXGI_ERROR_DEVICE_REMOVED; }
};

struct Fixture {
	friend D3D11Presenter &Presenter(Fixture, ProxyD3D11Device9 *dev);
	friend CRITICAL_SECTION &Lock(Fixture, ProxyD3D11Device9 *dev);
};
template<auto Pres, auto Api>
struct Access {
	friend D3D11Presenter &Presenter(Fixture, ProxyD3D11Device9 *dev) { return dev->*Pres; }
	friend CRITICAL_SECTION &Lock(Fixture, ProxyD3D11Device9 *dev) { return (dev->*Api).cs; }
};
template struct Access<&ProxyD3D11Device9::m_presenter, &ProxyD3D11Device9::m_apiLock>;

void FailPublish(const D3DMATRIX &, const D3DMATRIX &, uint64_t, bool, int64_t)
{
	++calls;
	RaiseException(0xE0000042u, 0, 0, nullptr);
}

HRESULT STDMETHODCALLTYPE Detour(void *p, const void *, const void *, HWND, const void *)
{
	if (phase == Fault::Before) RaiseException(0xE0000042u, 0, 0, nullptr);
	observed = static_cast<ProxyD3D11Device9 *>(p)->PresentInternal();
	if (phase == Fault::After) RaiseException(0xE0000042u, 0, 0, nullptr);
	return S_FALSE;
}
}

int main()
{
	int errors = 0;
	for (int multi = 0; multi < 2; ++multi) {
		auto *dev = new ProxyD3D11Device9(nullptr, nullptr, {}, 0, D3DDEVTYPE_HAL, multi ? D3DCREATE_MULTITHREADED : 0u);
		auto &cs = Lock(Fixture{}, dev);
		auto check = [&](Fault fault, HRESULT expected) {
			phase = fault;
			calls = 0;
			observed = S_OK;
			dev->SetDetourEntries(reinterpret_cast<void *>(&Detour), nullptr, nullptr);
			const HRESULT hr = dev->Present(nullptr, nullptr, nullptr, nullptr);
			if (hr != expected || cs.RecursionCount || calls != int(fault == Fault::During) ||
			    (fault == Fault::After && observed != D3DERR_DEVICELOST)) {
				std::printf("FAIL multi=%d phase=%d hr=%08lX expected=%08lX inner=%08lX calls=%d depth=%ld\n",
				            multi, int(fault), hr, expected, observed, calls, cs.RecursionCount);
				++errors;
			}
			while (cs.RecursionCount > 0) LeaveCriticalSection(&cs);
		};
		dev->SetDecoupledCallbacks(nullptr, &FailPublish, nullptr);
		check(Fault::During, D3DERR_DEVICELOST);
		Removed removed;
		Presenter(Fixture{}, dev).TextureLoss().Observe(&removed, DXGI_ERROR_DEVICE_REMOVED);
		check(Fault::After, D3DERR_DEVICELOST);
		check(Fault::Before, D3DERR_DEVICELOST);
		check(Fault::None, S_FALSE);
		dev->Release();
	}
	std::printf("Present result: %d failures\n", errors);
	return errors != 0;
}
