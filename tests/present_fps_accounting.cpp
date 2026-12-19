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
#include <dxgi.h>
#include "gfx/present_fps_accounting.h"

#include <cstdio>

#include "gfx/d3d11_presenter.h"
#include "core/debug_session.h"

#include <memory>

namespace {
using mc::gfx::D3D11Presenter;

// Exercise the actual DXGI retry and debug report without changing display mode.
struct Chain : IDXGISwapChain {
	UINT calls = 0;
	UINT lastFlags = 0;
	HRESULT STDMETHODCALLTYPE Present(UINT, UINT flags) override {
		lastFlags = flags;
		return ++calls == 1 ? DXGI_ERROR_INVALID_CALL : S_OK;
	}
	HRESULT STDMETHODCALLTYPE QueryInterface(REFIID, void **) override { return E_NOINTERFACE; }
	ULONG STDMETHODCALLTYPE AddRef() override { return 1; }
	ULONG STDMETHODCALLTYPE Release() override { return 1; }
	HRESULT STDMETHODCALLTYPE SetPrivateData(REFGUID, UINT, const void *) override { return E_NOTIMPL; }
	HRESULT STDMETHODCALLTYPE SetPrivateDataInterface(REFGUID, const IUnknown *) override { return E_NOTIMPL; }
	HRESULT STDMETHODCALLTYPE GetPrivateData(REFGUID, UINT *, void *) override { return E_NOTIMPL; }
	HRESULT STDMETHODCALLTYPE GetParent(REFIID, void **) override { return E_NOTIMPL; }
	HRESULT STDMETHODCALLTYPE GetDevice(REFIID, void **) override { return E_NOTIMPL; }
	HRESULT STDMETHODCALLTYPE GetBuffer(UINT, REFIID, void **) override { return E_NOTIMPL; }
	HRESULT STDMETHODCALLTYPE SetFullscreenState(BOOL, IDXGIOutput *) override { return E_NOTIMPL; }
	HRESULT STDMETHODCALLTYPE GetFullscreenState(BOOL *, IDXGIOutput **) override { return E_NOTIMPL; }
	HRESULT STDMETHODCALLTYPE GetDesc(DXGI_SWAP_CHAIN_DESC *) override { return E_NOTIMPL; }
	HRESULT STDMETHODCALLTYPE ResizeBuffers(UINT, UINT, UINT, DXGI_FORMAT, UINT) override { return E_NOTIMPL; }
	HRESULT STDMETHODCALLTYPE ResizeTarget(const DXGI_MODE_DESC *) override { return E_NOTIMPL; }
	HRESULT STDMETHODCALLTYPE GetContainingOutput(IDXGIOutput **) override { return E_NOTIMPL; }
	HRESULT STDMETHODCALLTYPE GetFrameStatistics(DXGI_FRAME_STATISTICS *) override { return E_NOTIMPL; }
	HRESULT STDMETHODCALLTYPE GetLastPresentCount(UINT *) override { return E_NOTIMPL; }
};

HRESULT (*g_submit)(D3D11Presenter &, Chain &){};
template<auto chain, auto submit> struct Probe {
	Probe() {
		g_submit = [](D3D11Presenter &p, Chain &swap) {
			p.*chain = &swap;
			float elapsed = 0;
			int64_t end = 0;
			const HRESULT hr = (p.*submit)(DXGI_PRESENT_ALLOW_TEARING, false, false, elapsed, end);
			p.*chain = nullptr;
			return hr;
		};
	}
	static Probe instance;
};
template<auto chain, auto submit> Probe<chain, submit> Probe<chain, submit>::instance{};
template struct Probe<&D3D11Presenter::m_swapChain, &D3D11Presenter::PresentSwapChain>;

bool TestRetry()
{
	Chain swap;
	auto p = std::make_unique<D3D11Presenter>();
	mc::DebugSessionExtraReset(false);
	mc::g_debugSessionActive.store(true);
	const bool retried = g_submit(*p, swap) == S_OK && swap.calls == 2 && swap.lastFlags == 0;
	const bool direct = g_submit(*p, swap) == S_OK && swap.calls == 3 && swap.lastFlags == DXGI_PRESENT_ALLOW_TEARING;
	mc::g_debugSessionActive.store(false);
	std::string report;
	mc::DebugSessionExtraAppendReport(report);
	if (!retried || !direct) return false;
	const auto pos = report.find("Present: sync0=");
	if (pos == std::string::npos) return false;
	std::puts(report.substr(pos, report.find('\n', pos) - pos).c_str());
	return report.find("Present: sync0=2 sync1=0 tearOn=1 tearOff=1") != std::string::npos;
}
} // namespace

int main()
{
	if (!TestRetry()) return 2;
	using mc::gfx::PresentFpsAccounting;
	PresentFpsAccounting stats{};
	stats.RecordMode(S_OK, 0, true, false);
	stats.RecordMode(DXGI_STATUS_OCCLUDED, 0, true, false);
	stats.RecordMode(S_OK, 0, false, true);
	stats.RecordMode(S_OK, 1, false, false);
	stats.RecordMode(E_FAIL, 1, false, false);
	if (stats.tearing != 1 || stats.synced != 1 || stats.retried != 1) return 3;
	stats.ResetWindow();
	if (stats.tearing || stats.synced || stats.retried) return 4;
	// A queued frame can be minimized, dropped or refused. Only the first real S_OK counts.
	auto present = [&](HRESULT result, int64_t tick) {
		const bool first = stats.IsFirstSubmission(result);
		stats.Record(result, tick);
		return first;
	};
	const bool occluded = present(DXGI_STATUS_OCCLUDED, 1);
	const bool failed = present(DXGI_ERROR_DEVICE_REMOVED, 2);
	stats.ResetWindow();
	const bool first = present(S_OK, 3);
	stats.ResetWindow();
	const bool later = present(S_OK, 4);
	if (occluded || failed || !first || later) {
		std::puts("FAIL: boot milestone must wait for the first accepted Present even across FPS windows");
		return 1;
	}
	stats = {};
	if (!present(S_OK, 1)) return 1;
	stats = {};
	if (stats.Record(DXGI_STATUS_OCCLUDED, 1) != 0 || stats.submitted != 0 ||
	    stats.Record(S_OK, 10) != 0 || stats.submitted != 1 ||
	    stats.Record(DXGI_ERROR_WAS_STILL_DRAWING, 11) != 0 ||
	    stats.Record(DXGI_ERROR_DEVICE_REMOVED, 12) != 0 ||
	    stats.Record(E_FAIL, 13) != 0 || stats.submitted != 1 ||
	    stats.Record(S_OK, 20) != 10 || stats.submitted != 2 || stats.attempts != 6) {
		std::puts("FAIL: issue #57 rejected presents must not inflate FPS or split frame intervals");
		return 1;
	}
	stats.ResetWindow();
	if (stats.submitted != 0 || stats.attempts != 0 || stats.Record(S_OK, 30) != 10) return 1;
	stats.ResetWindow();
	for (int64_t i = 31; i <= 120; ++i) {
		if (stats.Record(DXGI_STATUS_OCCLUDED, i) != 0) return 1;
	}
	if (stats.submitted != 0 || stats.attempts != 90) return 1;
	stats.ResetWindow();
	if (stats.Record(S_OK, 121) != 91 || stats.submitted != 1 || stats.attempts != 1) return 1;
	stats = {};
	if (stats.Record(S_OK, 500) != 0 || stats.submitted != 1) return 1;
	std::puts("present_fps_accounting: issue #57 passed");
}
