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
#include <cstdio>
#include <deque>
#include <unordered_map>
#include <vector>
#include <wrl/client.h>
#include "gfx/d3d11_device9.h"

using namespace mc::gfx;
using Microsoft::WRL::ComPtr;

struct Setup {
	friend bool Start(Setup, ProxyD3D11Device9 &);
};
template<auto Presenter, auto Entry, auto Dev, auto Ctx, auto Exec, auto Events, auto Slots, auto Wake,
         auto Done, auto Thread, auto Cmd, auto Slot, auto Sim>
struct Access {
	friend bool Start(Setup, ProxyD3D11Device9 &d)
	{
		auto &p = d.*Presenter;
		if (FAILED(D3D11CreateDevice(nullptr, D3D_DRIVER_TYPE_WARP, nullptr, 0, nullptr, 0,
		                             D3D11_SDK_VERSION, &(p.*Dev), nullptr, &(p.*Ctx)))) return false;
		if (!(p.*Exec).Init(p.*Dev, p.*Ctx) || !(p.*Events).Init()) return false;
		for (auto &slot : p.*Slots) slot.store(true);
		p.*Wake = CreateEventW(nullptr, FALSE, FALSE, nullptr);
		p.*Done = CreateEventW(nullptr, FALSE, FALSE, nullptr);
		if (!(p.*Wake) || !(p.*Done)) return false;
		p.*Thread = CreateThread(nullptr, 0, Entry, &p, 0, nullptr);
		d.*Cmd = &p.AcquireWriteSlot(d.*Slot);
		d.*Sim = GetCurrentThreadId();
		return (p.*Thread) != nullptr;
	}
};
using P = D3D11Presenter;
using D = ProxyD3D11Device9;
template struct Access<&D::m_presenter, &P::ThreadEntry, &P::m_dev, &P::m_ctx, &P::m_exec, &P::m_slotEvents,
                       &P::m_slotFree, &P::m_evWake, &P::m_evSyncDone, &P::m_thread, &D::m_curCmd,
                       &D::m_curSlot, &D::m_simThreadId>;

static bool Burst(ProxyD3D11Device9 &d)
{
	ComPtr<IDirect3DSurface9> rt;
	if (FAILED(d.CreateRenderTarget(512, 512, D3DFMT_A8R8G8B8, D3DMULTISAMPLE_NONE, 0, FALSE, &rt, nullptr))) return false;
	unsigned shadows = 0;
	for (unsigned i = 0; i <= 75; ++i) {
		ComPtr<IDirect3DSurface9> cpu;
		if (FAILED(d.CreateOffscreenPlainSurface(512, 512, D3DFMT_A8R8G8B8, D3DPOOL_SYSTEMMEM, &cpu, nullptr))) return false;
		const DWORD color = 0xFF334400u + i;
		if (FAILED(d.ColorFill(rt.Get(), nullptr, color)) || FAILED(d.GetRenderTargetData(rt.Get(), cpu.Get()))) return false;
		auto *surface = static_cast<D11Surface9 *>(cpu.Get());
		if (!surface->D3DTex() || !surface->IsGpuWritten()) return false;
		// An intervening write must not change the snapshot from GetRenderTargetData.
		if (i == 75 && FAILED(d.ColorFill(rt.Get(), nullptr, 0xFF998877))) return false;
		for (int pass = 0; pass < 2; ++pass) {
			D3DLOCKED_RECT lock{};
			if (FAILED(cpu->LockRect(&lock, nullptr, D3DLOCK_READONLY)) || !lock.pBits || lock.Pitch != 2048) return false;
			const auto *px = static_cast<const DWORD *>(lock.pBits);
			for (unsigned j = 0; j < 512u * 512u; ++j)
				if (px[j] != color) { printf("bad pixel %u at %u: %08lX\n", i, j, px[j]); return false; }
			if (FAILED(cpu->UnlockRect())) return false;
		}
		if (i < 75) shadows += surface->D3DTex() != nullptr;
		else if (!surface->D3DTex()) return false;
	}
	printf("75 immediate locks: redundant shadow surfaces=%u, intervening write preserved\n", shadows);
	return shadows == 0;
}

int main()
{
	ComPtr<ProxyD3D11Device9> dev;
	dev.Attach(new ProxyD3D11Device9(nullptr, nullptr, {}, 0, D3DDEVTYPE_HAL, 0));
	if (!Start(Setup{}, *dev.Get())) return 2;
	return Burst(*dev.Get()) ? 0 : 1;
}
