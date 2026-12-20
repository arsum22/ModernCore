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
#include "core/debug_cpu_profiler.h"
#include "gfx/d3d11_cmd_stream.h"
#include "gfx/d3d11_presenter.h"
#include "gfx/d3d11_resources.h"
#include "gfx/world2d_reproj.h"
#include <algorithm>
#include <new>
#include <cstdio>
#include <thread>
#include "gfx/d3d11_device9.h"
using namespace mc::gfx;

#include "core/debug_diag.h"
#include "core/debug_session.h"

template<class Tag, auto member> struct Access {
	Access() { Tag::value=member; }
	static Access inst;
};
template<class Tag, auto member> Access<Tag,member> Access<Tag,member>::inst{};
struct Presenter { inline static D3D11Presenter ProxyD3D11Device9::*value{}; };
struct StaticThread { inline static HANDLE D3D11Presenter::*value{}; };
struct StaticWake { inline static HANDLE D3D11Presenter::*value{}; };
struct StaticSyncDone { inline static HANDLE D3D11Presenter::*value{}; };
struct StaticSync { inline static D3D11Presenter::SyncTaskFn D3D11Presenter::*value{}; };
template struct Access<Presenter, &ProxyD3D11Device9::m_presenter>;
template struct Access<StaticThread, &D3D11Presenter::m_thread>;
template struct Access<StaticWake, &D3D11Presenter::m_evWake>;
template struct Access<StaticSyncDone, &D3D11Presenter::m_evSyncDone>;
template struct Access<StaticSync, &D3D11Presenter::m_syncFn>;
struct User { inline static void *D3D11Presenter::*value{}; };
template struct Access<User, &D3D11Presenter::m_syncUser>;

int main()
{
	ID3D11Device *warp = nullptr;
	if (FAILED(D3D11CreateDevice(nullptr, D3D_DRIVER_TYPE_WARP, nullptr, 0, nullptr, 0,
	                              D3D11_SDK_VERSION, &warp, nullptr, nullptr))) return 1;
	auto *dev = new ProxyD3D11Device9(nullptr, nullptr, {}, 0, D3DDEVTYPE_HAL, 0);
	D3D11_TEXTURE2D_DESC td{512, 512, 1, 1, DXGI_FORMAT_B8G8R8A8_UNORM, {1, 0}, D3D11_USAGE_DEFAULT,
	                       D3D11_BIND_SHADER_RESOURCE, 0, 0};
	ID3D11Texture2D *tex = nullptr;
	if (FAILED(warp->CreateTexture2D(&td, nullptr, &tex))) return 1;
	const D3DSURFACE_DESC d{D3DFMT_A8R8G8B8, D3DRTYPE_SURFACE, D3DUSAGE_DYNAMIC, D3DPOOL_DEFAULT,
	                        D3DMULTISAMPLE_NONE, 0, 512, 512};
	auto *surf = new D11Surface9(dev, nullptr, tex, nullptr, nullptr, nullptr, 0, d, false);
	if (!surf->EnsureCpuBuf()) return 1;
	auto &buf = surf->CpuBuf();
	memset(buf.data(), 0x63, buf.size());
	auto *queued = buf.retainShare();
	surf->MarkGpuWritten();
	D3DLOCKED_RECT lr{};
	const auto start = mc::Diag().readbackCnt.load();
	const RECT full{0, 0, 512, 512};
	bool ok = SUCCEEDED(surf->LockRect(&lr, &full, D3DLOCK_DISCARD)) && lr.pBits && lr.Pitch == 2048;
	const auto reads = mc::Diag().readbackCnt.load() - start;
	std::printf("Discarded surface, GPU reads = %u\n", unsigned(reads));
	ok &= reads == 0 && queued->ptr != lr.pBits;
	if (lr.pBits) memset(lr.pBits, 0x11, buf.size());
	ok &= queued->ptr[0] == 0x63 && queued->ptr[buf.size()-1] == 0x63;
	queued->Release();
	// With no running presenter the read cannot complete. Retain the shared bytes until success.
	auto *second = buf.retainShare();
	const bool read = dev->ReadbackSurfaceToCpu(surf, "test");
	std::printf("Failed read detached CPU copy = %d\n", buf.data() != second->ptr);
	ok &= !read && buf.data() == second->ptr;
	second->Release();
	surf->Release();
	D3DSURFACE_DESC readDesc = d;
	readDesc.Pool = D3DPOOL_SYSTEMMEM;
	readDesc.Usage = 0;
	auto *cpu = new D11Surface9(dev, nullptr, tex, nullptr, nullptr, nullptr, 0, readDesc, false);
	if (!cpu->EnsureCpuBuf()) return 1;
	memset(cpu->CpuBuf().data(), 0x55, cpu->CpuBuf().size());
	auto *old = cpu->CpuBuf().retainShare();
	ID3D11DeviceContext *ctx = nullptr;
	warp->GetImmediateContext(&ctx);
	std::vector<unsigned> image(512 * 512);
	for (unsigned i = 0; i < image.size(); ++i) image[i] = 0xFF420000u ^ i;
	ctx->UpdateSubresource(tex, 0, nullptr, image.data(), 2048, 0);
	cpu->MarkGpuWritten();
	auto &pres = dev->*Presenter::value;
	HANDLE wake = CreateEventW(nullptr, FALSE, FALSE, nullptr);
	HANDLE done = CreateEventW(nullptr, FALSE, FALSE, nullptr);
	if (!wake || !done) return 1;
	pres.*StaticWake::value = wake;
	pres.*StaticSyncDone::value = done;
	std::thread renderer([&] {
		WaitForSingleObject(wake, INFINITE);
		if (auto fn = pres.*StaticSync::value) fn(pres.*User::value, warp, ctx);
		SetEvent(done);
	});
	pres.*StaticThread::value = renderer.native_handle();
	mc::DebugSessionExtraReset(true, false);
	mc::g_debugSessionActive.store(true, std::memory_order_release);
	const auto before = mc::Diag().readbackCnt.load();
	const HRESULT hr = cpu->LockRect(&lr, nullptr, D3DLOCK_READONLY);
	SetEvent(wake);
	renderer.join();
	pres.*StaticThread::value = nullptr;
	pres.*StaticWake::value = pres.*StaticSyncDone::value = nullptr;
	pres.*StaticSync::value = nullptr;
	pres.*User::value = nullptr;
	CloseHandle(wake);
	CloseHandle(done);
	ok &= SUCCEEDED(hr) && lr.pBits && lr.Pitch == 2048 && !memcmp(lr.pBits, image.data(), image.size() * 4);
	ok &= old->ptr[0] == 0x55 && old->ptr[old->sz - 1] == 0x55;
	if (SUCCEEDED(hr)) cpu->UnlockRect();
	lr = {};
	const HRESULT again = cpu->LockRect(&lr, nullptr, D3DLOCK_READONLY);
	ok &= SUCCEEDED(again) && lr.pBits && !memcmp(lr.pBits, image.data(), image.size() * 4);
	ok &= mc::Diag().readbackCnt.load() == before + 1;
	if (SUCCEEDED(again)) cpu->UnlockRect();
	std::printf("512x512 GPU image and repeat CPU lock: %s\n", ok ? "PASS" : "FAIL");
	mc::g_debugSessionActive.store(false, std::memory_order_release);
	std::string report;
	mc::DebugSessionExtraAppendReport(report);
	const auto marker = report.find("[MC_TEXTURE_READ size=512x512 pool=2 gpuWritten=1 shadow=0 count=1 ");
	std::printf("Readback origin in report = %d\n", marker != std::string::npos);
	ok &= marker != std::string::npos && report.find("caller=", marker) != std::string::npos;
	old->Release();
	cpu->Release();
	ctx->Release();
	tex->Release();
	dev->Release();
	warp->Release();
	return ok ? 0 : 1;
}
