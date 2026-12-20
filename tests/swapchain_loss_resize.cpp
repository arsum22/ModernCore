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

#include <deque>
#include <unordered_map>
#include <vector>
#include <cstdio>

#define private public
#include "gfx/d3d11_presenter.h"
#undef private

namespace {
using mc::gfx::D3D11Presenter;

struct SwapChain : IDXGISwapChain {
	HRESULT resizeResult = S_OK;
	unsigned resizes = 0, acquires = 0;

	HRESULT STDMETHODCALLTYPE QueryInterface(REFIID, void **) override { return E_NOINTERFACE; }
	ULONG STDMETHODCALLTYPE AddRef() override { return 2; }
	ULONG STDMETHODCALLTYPE Release() override { return 1; }
	HRESULT STDMETHODCALLTYPE SetPrivateData(REFGUID, UINT, const void *) override { return E_NOTIMPL; }
	HRESULT STDMETHODCALLTYPE SetPrivateDataInterface(REFGUID, const IUnknown *) override { return E_NOTIMPL; }
	HRESULT STDMETHODCALLTYPE GetPrivateData(REFGUID, UINT *, void *) override { return E_NOTIMPL; }
	HRESULT STDMETHODCALLTYPE GetParent(REFIID, void **) override { return E_NOTIMPL; }
	HRESULT STDMETHODCALLTYPE GetDevice(REFIID, void **) override { return E_NOTIMPL; }
	HRESULT STDMETHODCALLTYPE Present(UINT, UINT) override { return E_NOTIMPL; }
	HRESULT STDMETHODCALLTYPE GetBuffer(UINT, REFIID, void **) override { ++acquires; return DXGI_ERROR_INVALID_CALL; }
	HRESULT STDMETHODCALLTYPE SetFullscreenState(BOOL, IDXGIOutput *) override { return E_NOTIMPL; }
	HRESULT STDMETHODCALLTYPE GetFullscreenState(BOOL *, IDXGIOutput **) override { return E_NOTIMPL; }
	HRESULT STDMETHODCALLTYPE GetDesc(DXGI_SWAP_CHAIN_DESC *) override { return E_NOTIMPL; }
	HRESULT STDMETHODCALLTYPE ResizeBuffers(UINT, UINT, UINT, DXGI_FORMAT, UINT) override { ++resizes; return resizeResult; }
	HRESULT STDMETHODCALLTYPE ResizeTarget(const DXGI_MODE_DESC *) override { return E_NOTIMPL; }
	HRESULT STDMETHODCALLTYPE GetContainingOutput(IDXGIOutput **) override { return E_NOTIMPL; }
	HRESULT STDMETHODCALLTYPE GetFrameStatistics(DXGI_FRAME_STATISTICS *) override { return E_NOTIMPL; }
	HRESULT STDMETHODCALLTYPE GetLastPresentCount(UINT *) override { return E_NOTIMPL; }
};

std::atomic<bool> failAtPark{false};
struct RemovedDevice {
	HRESULT GetDeviceRemovedReason() { return DXGI_ERROR_DRIVER_INTERNAL_ERROR; }
};

DWORD WINAPI RenderSync(void *user)
{
	auto &p = *static_cast<D3D11Presenter *>(user);
	for (;;) {
		if (WaitForSingleObject(p.m_evWake, INFINITE) != WAIT_OBJECT_0) return 1;
		if (p.m_stop.load(std::memory_order_acquire)) return 0;
		AcquireSRWLockExclusive(&p.m_queueLock);
		const auto fn = p.m_syncFn;
		void *ctx = p.m_syncUser;
		p.m_syncFn = nullptr;
		p.m_syncUser = nullptr;
		ReleaseSRWLockExclusive(&p.m_queueLock);
		if (fn && failAtPark.exchange(false)) {
			RemovedDevice dev;
			p.TextureLoss().Observe(&dev, DXGI_ERROR_DEVICE_REMOVED);
		}
		if (fn) fn(ctx, p.m_dev, nullptr);
		SetEvent(p.m_evSyncDone);
	}
}
}

int main()
{
	static D3D11Presenter p;
	SwapChain chain;
	p.m_swapChain = &chain;
	p.m_evWake = CreateEventW(nullptr, FALSE, FALSE, nullptr);
	p.m_evSyncDone = CreateEventW(nullptr, TRUE, FALSE, nullptr);
	p.m_evMainPaused = CreateEventW(nullptr, TRUE, FALSE, nullptr);
	p.m_evMainResume = CreateEventW(nullptr, TRUE, FALSE, nullptr);
	if (!p.m_evWake || !p.m_evSyncDone || !p.m_evMainPaused || !p.m_evMainResume) return 1;
	p.m_thread = CreateThread(nullptr, 0, RenderSync, &p, 0, nullptr);
	if (!p.m_thread) return 2;
	ID3D11Device *device = nullptr;
	if (FAILED(D3D11CreateDevice(nullptr, D3D_DRIVER_TYPE_WARP, nullptr, 0, nullptr, 0, D3D11_SDK_VERSION,
	                            &device, nullptr, nullptr))) return 3;

	bool ok = true;
	auto check = [&](bool condition, const char *message) {
		if (!condition) { puts(message); ok = false; }
	};
	p.m_dev = device;
	p.m_hwndThreadId = GetCurrentThreadId();
	p.m_deviceRemoved.store(true);
	chain.resizeResult = DXGI_ERROR_DEVICE_REMOVED;
	p.ResizeSwapChain(1920, 1200, true);
	check(chain.resizes == 0 && chain.acquires == 0, "FAIL: WM_SIZE reused the swap chain after confirmed device loss");
	p.m_hwndThreadId = 0;
	p.ResizeSwapChain(1920, 1200, true);
	check(chain.resizes == 0 && chain.acquires == 0, "FAIL: render-thread resize reused a lost swap chain");

	p.m_deviceRemoved.store(false);
	chain.resizes = chain.acquires = 0;
	for (const auto failure : {DXGI_ERROR_INVALID_CALL, DXGI_ERROR_WAS_STILL_DRAWING, DXGI_ERROR_ACCESS_LOST,
	                           DXGI_ERROR_NOT_CURRENTLY_AVAILABLE, DXGI_ERROR_NONEXCLUSIVE, E_OUTOFMEMORY}) {
		chain.resizes = chain.acquires = 0;
		chain.resizeResult = failure;
		p.ResizeSwapChain(1920, 1200, true);
		check(!p.IsDeviceRemoved() && !p.m_needSwapRecreate.load() && chain.resizes == 1 && chain.acquires == 1,
		      "FAIL: transient resize stopped a usable swap chain");
	}
	chain.resizeResult = S_OK;
	p.ResizeSwapChain(1280, 720, true);
	check(p.SwapWidth() == 1280 && p.SwapHeight() == 720 && !p.IsDeviceRemoved(),
	      "FAIL: successful resize lost its dimensions or marked device lost");

	p.m_dev = nullptr;
	chain.resizes = chain.acquires = 0;
	chain.resizeResult = DXGI_ERROR_DEVICE_REMOVED;
	p.ResizeSwapChain(1920, 1200, true);
	check(p.IsDeviceRemoved() && chain.resizes == 1 && chain.acquires == 0,
	      "FAIL: device loss during ResizeBuffers was ignored");
	p.ResizeSwapChain(1920, 1200, true);
	check(chain.resizes == 1 && p.SwapWidth() == 1280 && p.SwapHeight() == 720,
	      "FAIL: loss was retried or published an unsuccessful size");

	// During a display switch DXGI can lose just the swap chain. WARP still reports S_OK.
	p.m_dev = device;
	p.m_deviceRemoved.store(false);
	for (const auto failure : {DXGI_ERROR_DEVICE_REMOVED, DXGI_ERROR_DEVICE_RESET}) {
		for (const DWORD owner : {GetCurrentThreadId(), DWORD{0}}) {
			p.m_hwndThreadId = owner;
			p.m_needSwapRecreate.store(false);
			p.m_fseSyncDue.store(false);
			chain.resizes = chain.acquires = 0;
			chain.resizeResult = failure;
			p.ResizeSwapChain(1920, 1200, true);
			check(!p.IsDeviceRemoved() && p.m_needSwapRecreate.load() && p.m_fseSyncDue.load(),
			      "FAIL: invalid swap chain on a healthy device did not schedule recreation");
			check(chain.resizes == 1 && chain.acquires == 0 && p.SwapWidth() == 1280,
			      "FAIL: attempted GetBuffer on an invalidated swap chain");
			p.ResizeSwapChain(1920, 1200, true);
			check(chain.resizes == 1, "FAIL: repeated resize before scheduled recreation");
		}
	}
	p.m_hwnd = CreateWindowExW(0, L"STATIC", L"", WS_POPUP, 0, 0, 640, 360, nullptr, nullptr, nullptr, nullptr);
	if (!p.m_hwnd || FAILED(CreateDXGIFactory1(IID_PPV_ARGS(&p.m_factory)))) return 6;
	p.m_hwndThreadId = GetCurrentThreadId();
	p.ResizeSwapChain(640, 360, true);
	p.SyncExclusiveFullscreenMain(false);
	check(!p.m_needSwapRecreate.load() && p.m_bbRtv && p.m_bbTex,
	      "FAIL: real WARP backbuffer unavailable after display transition");
	D3D11_TEXTURE2D_DESC desc{};
	if (p.m_bbTex) p.m_bbTex->GetDesc(&desc);
	check(desc.Width == 640 && desc.Height == 360 && p.SwapWidth() == 640 && p.SwapHeight() == 360,
	      "FAIL: recreation dropped the most recent resize");

	// A texture upload can report a real removal between requesting the pause and parking RenderThread.
	auto *before = p.m_swapChain;
	p.m_needSwapRecreate.store(true);
	failAtPark.store(true);
	p.SyncExclusiveFullscreenMain(false);
	check(!failAtPark.load() && p.m_swapChain == before && p.IsDeviceRemoved() && !p.m_bbRtv &&
	      p.TextureLoss().Reason() == DXGI_ERROR_DRIVER_INTERNAL_ERROR, "FAIL: concurrent removal was ignored");
	p.ResizeSwapChain(320, 240, true);
	check(p.SwapWidth() == 640 && p.IsDeviceRemoved(), "FAIL: concurrent removal did not block next resize");

	if (p.m_bbRtv) { p.m_bbRtv->Release(); p.m_bbRtv = nullptr; }
	if (p.m_bbTex) { p.m_bbTex->Release(); p.m_bbTex = nullptr; }
	if (p.m_swapChain) p.m_swapChain->Release();
	p.m_factory->Release();
	p.m_factory = nullptr;
	DestroyWindow(p.m_hwnd);
	p.m_hwnd = nullptr;
	p.m_dev = nullptr;

	p.m_stop.store(true, std::memory_order_release);
	SetEvent(p.m_evWake);
	if (WaitForSingleObject(p.m_thread, 5000) != WAIT_OBJECT_0) return 4;
	CloseHandle(p.m_thread);
	CloseHandle(p.m_evWake);
	CloseHandle(p.m_evSyncDone);
	CloseHandle(p.m_evMainPaused);
	CloseHandle(p.m_evMainResume);
	p.m_thread = nullptr;
	p.m_swapChain = nullptr;
	device->Release();
	if (ok) puts("PASS: resize stops using a removed device and preserves normal resize handling");
	return ok ? 0 : 5;
}
