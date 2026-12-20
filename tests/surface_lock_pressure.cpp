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
#include "gfx/d3d11_resources.h"
#include <cstdio>
#include <cstring>

using namespace mc::gfx;

namespace {
thread_local size_t refused;
thread_local int failures;
constexpr size_t kFrame = 1920u * 1080u * 4u;
constexpr size_t kLarger = 2560u * 1440u * 4u;

bool Surface(bool partial)
{
	RawByteBufTrim();
	auto *spare = RawByteBufAlloc(kLarger);
	auto *smallest = RawByteBufAlloc(kFrame + 4096u);
	if (!spare || !smallest) return false;
	memset(smallest, 0x55, kFrame + 4096u);
	RawByteBufRecycle(spare, kLarger);
	RawByteBufRecycle(smallest, kFrame + 4096u);
	bool ok = false;
	{
		D3DSURFACE_DESC desc{};
		desc.Width = 1920;
		desc.Height = 1080;
		desc.Format = D3DFMT_A8R8G8B8;
		desc.Pool = D3DPOOL_MANAGED;
		D11Surface9 surface(nullptr, nullptr, nullptr, nullptr, nullptr, nullptr, 0, desc, false);
		D3DLOCKED_RECT rect{};
		const RECT area{7, 17, 120, 50};
		const size_t offset = partial ? (17u * 1920u + 7u) * 4u : 0u;
		refused = kFrame;
		const auto hr = surface.LockRect(&rect, partial ? &area : nullptr, 0);
		refused = 0;
		printf("partial=%d hr=%08lX pitch=%d\n", partial, static_cast<unsigned long>(hr), rect.Pitch);
		ok = hr == D3D_OK && rect.Pitch == 7680 && rect.pBits == smallest + offset &&
		     surface.CpuBuf().size() == kFrame && (!partial || smallest[0] == 0);
		if (SUCCEEDED(hr)) {
			memset(rect.pBits, 0x77, partial ? 452u : kFrame);
			ok &= smallest[kFrame] == 0x55 && SUCCEEDED(surface.UnlockRect());
		}
	}
	auto *returned = RawByteBufAlloc(kFrame + 4096u);
	ok &= returned == smallest;
	delete[] returned;
	RawByteBufTrim();
	return ok;
}

bool Detach()
{
	RawByteBuf live;
	if (!live.allocate(kFrame, true)) return false;
	live.data()[kFrame - 1] = 0x42;
	auto *queued = live.retainShare();
	refused = kFrame;
	bool ok = !live.ensureWritable() && live.data() == queued->ptr;
	auto *large = RawByteBufAlloc(kLarger);
	RawByteBufRecycle(large, kLarger);
	ok &= large && live.ensureWritable() && live.data() == large && live.data()[kFrame - 1] == 0x42;
	refused = 0;
	if (ok) {
		live.data()[kFrame - 1] = 0x33;
		ok &= queued->ptr[kFrame - 1] == 0x42;
	}
	queued->Release();
	return ok;
}
}

void *operator new[](size_t n, const std::nothrow_t &) noexcept
{
	if (refused && n == refused) { ++failures; return nullptr; }
	return ::operator new(n, std::nothrow);
}

int main()
{
	bool ok = Surface(false);
	ok &= Surface(true);
	ok &= Detach();
	RawByteBufTrim();
	printf("refused=%d recovery=%d\n", failures, ok);
	return ok && failures == 4 ? 0 : 1;
}
