// Copyright (c) 2026 Softik Inquisitor (https://t.me/softik_inquisitor). SPDX-License-Identifier: CC-BY-NC-SA-4.0 (see LICENSE).
#include <cstdio>
#include <dxgi.h>
#include <fstream>
#include <iterator>
#include <string>

namespace {
struct TestSwapChain {
	HRESULT mode;
	HRESULT resize;
	unsigned entries = 0;
	unsigned resizes = 0;

	HRESULT SetFullscreenState(BOOL enter, IDXGIOutput *)
	{
		if (!enter) return E_UNEXPECTED;
		++entries;
		return mode;
	}

	HRESULT ResizeBuffers(UINT count, UINT w, UINT h, DXGI_FORMAT fmt, UINT flags)
	{
		if (count != 3 || w != 1920 || h != 1080 || fmt != DXGI_FORMAT_B8G8R8A8_UNORM || flags != 0)
			return E_INVALIDARG;
		++resizes;
		return resize;
	}
};
}

#include "gfx/swapchain_transition.h"

int main()
{
	int failures = 0;
	auto check = [&](HRESULT mode, HRESULT resize, unsigned calls, bool active, bool recreate) {
		TestSwapChain sc{ mode, resize };
		const auto result = mc::gfx::EnterExclusive(sc, nullptr, 3, 1920, 1080, 0);
		if (sc.entries != 1 || sc.resizes != calls || result.Active() != active || result.NeedsRecreate() != recreate) {
			fprintf(stderr, "[FAIL] #33 mode=%08lX resize=%08lX calls=%u active=%d recreate=%d\n",
			        mode, resize, sc.resizes, result.Active(), result.NeedsRecreate());
			++failures;
		}
	};
	check(S_OK, S_OK, 1, true, false);
	check(DXGI_STATUS_MODE_CHANGE_IN_PROGRESS, S_OK, 0, false, false);
	check(DXGI_ERROR_NOT_CURRENTLY_AVAILABLE, S_OK, 0, false, false);
	check(DXGI_ERROR_DEVICE_REMOVED, S_OK, 0, false, true);
	check(DXGI_ERROR_DEVICE_RESET, S_OK, 0, false, true);
	check(S_OK, DXGI_ERROR_INVALID_CALL, 1, false, true);
	check(S_OK, DXGI_ERROR_DEVICE_REMOVED, 1, false, true);
	check(S_OK, DXGI_ERROR_DEVICE_RESET, 1, false, true);
	auto resetCase = [&](unsigned frame, bool display, bool fse, bool exclusive, bool windowChange,
	                     bool newMode, UINT width, UINT height, unsigned expected) {
		TestSwapChain sc{ S_OK, S_OK };
		const mc::gfx::ResetDisplayState prior{ display, fse, exclusive, windowChange };
		if (mc::gfx::NeedsSwapResize(prior.ForceResize(frame, newMode), width, height, 1920, 1080))
			sc.ResizeBuffers(3, 1920, 1080, DXGI_FORMAT_B8G8R8A8_UNORM, 0);
		if (sc.resizes != expected) {
			fprintf(stderr, "[FAIL] #54 frame=%u expected=%u resizes=%u\n", frame, expected, sc.resizes);
			++failures;
		}
	};
	resetCase(1, false, false, false, false, false, 1920, 1080, 0);
	resetCase(1, false, false, false, false, false, 1280, 1080, 1);
	resetCase(1, false, false, false, false, false, 1920, 720, 1);
	resetCase(2, false, false, false, false, false, 1920, 1080, 1);
	resetCase(1, true,  false, false, false, false, 1920, 1080, 1);
	resetCase(1, false, true,  false, false, false, 1920, 1080, 1);
	resetCase(1, false, false, true,  false, false, 1920, 1080, 1);
	resetCase(1, false, false, false, true,  false, 1920, 1080, 1);
	resetCase(1, false, false, false, false, true,  1920, 1080, 1);
	std::ifstream source("src/gfx/d3d11_device_core.cpp");
	const std::string code((std::istreambuf_iterator<char>(source)), std::istreambuf_iterator<char>());
	const auto reset = code.find("HRESULT ProxyD3D11Device9::ResetInternal(");
	const auto end = code.find("HRESULT STDMETHODCALLTYPE ProxyD3D11Device9::EndScene()", reset);
	const auto unconditional = code.find("m_pp.BackBufferHeight, true);", reset);
	if (reset == std::string::npos || end == std::string::npos || unconditional < end) {
		puts("[FAIL] D3D9 Reset forces a DXGI resize even before submitting the first frame");
		++failures;
	}
	if (failures) return 1;
	puts("swapchain_transition: PASS");
	return 0;
}
