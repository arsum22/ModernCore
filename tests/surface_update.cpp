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
#include "gfx/d3d11_device9.h"
#include <cstdio>
#include <cstring>

int main()
{
	using namespace mc::gfx;
	D3DSURFACE_DESC d{};
	d.Width = d.Height = 8;
	d.Format = D3DFMT_R5G6B5;
	D11Surface9 source(nullptr, nullptr, nullptr, nullptr, nullptr, nullptr, 0, d, true);
	D11Surface9 dest(nullptr, nullptr, nullptr, nullptr, nullptr, nullptr, 0, d, true);
	if (!source.EnsureCpuBuf(true) || !dest.EnsureCpuBuf(true)) return 2;
	memset(source.CpuBuf().data(), 0xff, source.CpuBuf().size());
	memset(dest.CpuBuf().data(), 0x0, dest.CpuBuf().size());
	auto *dev = new ProxyD3D11Device9(nullptr, nullptr, {}, 0, D3DDEVTYPE_HAL, 0);
	const RECT pixel{1, 1, 2, 2};
	const POINT at{2, 2};
	const POINT edge{1, 0};
	int failures = 0;
	if (FAILED(dev->UpdateSurface(&source, &pixel, &dest, &at))) ++failures;
	for (int y = 0; y < 8; ++y) {
		const auto *row = dest.CpuBuf().data() + y * dest.CpuPitch();
		for (int x = 0; x < 16; ++x) {
			const unsigned expected = (y == 2 && (x == 4 || x == 5)) ? 0xffu : 0u;
			if (row[x] != expected) ++failures;
		}
	}
	if (SUCCEEDED(dev->UpdateSurface(&source, nullptr, &dest, &edge))) {
		puts("FAIL clipped destination copy reported success");
		++failures;
	}
	dev->Release();
	printf("surface_update failures=%d\n",failures);
	return failures != 0;
}
