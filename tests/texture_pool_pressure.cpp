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

namespace {
using namespace mc::gfx;
using Device = ProxyD3D11Device9;
struct Fixture {
	friend bool Test(Fixture, Device &);
};

template<auto Presenter, auto Dev, auto Slots, auto Frame, auto PoolBytes, auto Pool, auto Cutoff, auto Trim>
struct Access {
	friend bool Test(Fixture, Device &d)
	{
		auto &p = d.*Presenter;
		auto &gpu = p.*Dev;
		if (FAILED(D3D11CreateDevice(nullptr, D3D_DRIVER_TYPE_WARP, nullptr, 0, nullptr, 0,
		                             D3D11_SDK_VERSION, &gpu, nullptr, nullptr))) return false;
		for (auto &slot : p.*Slots) slot.store(true);
		auto recycle = [&](UINT size, DXGI_FORMAT fmt) {
			D3D11_TEXTURE2D_DESC td{size, size, 1, 1, fmt, {1, 0}, D3D11_USAGE_DEFAULT,
			                         D3D11_BIND_SHADER_RESOURCE, 0, 0};
			ID3D11Texture2D *tex = nullptr;
			ID3D11ShaderResourceView *srv = nullptr;
			if (FAILED(gpu->CreateTexture2D(&td, nullptr, &tex))) return false;
			if (FAILED(gpu->CreateShaderResourceView(tex, nullptr, &srv))) { tex->Release(); return false; }
			d.RecyclePooledTex({size, size, 1, fmt, fmt, td.BindFlags, 0, false}, tex, srv, nullptr);
			return true;
		};
		(d.*Frame).store(120);
		if (!recycle(512, DXGI_FORMAT_BC1_UNORM)) return false;
		(d.*Frame).store(127);
		if (!recycle(256, DXGI_FORMAT_B8G8R8A8_UNORM)) return false;
		if ((d.*Pool).size() != 2 || d.*PoolBytes != 393216u) return false;

		// Reserve address ranges only in this x86 test process. Do not commit physical pages.
		void *ranges[256]{};
		unsigned count = 0;
		while (mc::SentinelQueryFreeVaMB() > 360 && count < _countof(ranges)) {
			void *r = VirtualAlloc(nullptr, 16u << 20, MEM_RESERVE, PAGE_NOACCESS);
			if (!r) break;
			ranges[count++] = r;
		}
		const unsigned freeMB = mc::SentinelQueryFreeVaMB();
		const auto hr = d.Present(nullptr, nullptr, nullptr, nullptr);
		while (count) VirtualFree(ranges[--count], 0, MEM_RELEASE);
		printf("before=393216 after=%llu entries=%zu freeMB=%u hr=%08lX\n",
		       d.*PoolBytes, (d.*Pool).size(), freeMB, static_cast<unsigned long>(hr));
		if (!freeMB || freeMB >= 450 || FAILED(hr) || (d.*Pool).size() != 1 ||
		    d.*PoolBytes != 262144 || (d.*Pool)[0].retireFrame != 132 || d.*Cutoff) return false;
		for (unsigned i = 0; i < 20; ++i) {
			if (!recycle(512, DXGI_FORMAT_BC1_UNORM)) return false;
		}
		(d.*Frame).store(133);
		d.*Cutoff = 133;
		(d.*Trim)();
		if ((d.*Pool).size() != 5 || d.*Cutoff != 133) return false;
		if (!recycle(256, DXGI_FORMAT_B8G8R8A8_UNORM)) return false;
		(d.*Frame).store(140);
		(d.*Trim)();
		return (d.*Pool).size() == 1 && d.*PoolBytes == 262144 &&
		       (d.*Pool)[0].retireFrame == 138 && !(d.*Cutoff);
	}
};
template struct Access<&Device::m_presenter, &D3D11Presenter::m_dev, &D3D11Presenter::m_slotFree,
                       &Device::m_frameId, &Device::m_texPoolBytes, &Device::m_tex2dPool,
                       &Device::m_trimTexThrough, &Device::TrimRetiredTextures>;
}

int main()
{
	auto *d = new Device(nullptr, nullptr, {}, 0, D3DDEVTYPE_HAL, 0);
	const bool ok = Test(Fixture{}, *d);
	d->Release();
	return ok ? 0 : 1;
}
