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
#include "gfx/d3d9_bridge.cpp"
#include "core/log.cpp"
#include <cstdio>
#include "main.cpp"
#include "retained/leaf_capture.cpp"

static int failures;

static void Check(bool ok, const char *message)
{
	if (ok) return;
	++failures;
	std::printf("FAIL %s\n", message);
}

static WNDPROC nextProc;
static unsigned filters;
static constexpr UINT kProbe = WM_APP + 117;

static LRESULT CALLBACK GameProc(HWND hwnd, UINT msg, WPARAM w, LPARAM l)
{
	if (msg == kProbe) return 117;
	return DefWindowProcW(hwnd, msg, w, l);
}

static LRESULT CALLBACK OuterProc(HWND hwnd, UINT msg, WPARAM w, LPARAM l)
{
	return CallWindowProcW(nextProc, hwnd, msg, w, l);
}

static bool Filter(HWND, UINT msg, WPARAM, LPARAM)
{
	if (msg == kProbe) ++filters;
	return false;
}

static bool detached;
static void StopDevice()
{
	detached = mc::gfx::g_mainDevice == nullptr;
	Check(mc::gfx::g_mainSlotBusy.load(), "slot reusable before shutdown completed");
	OnMainDeviceShutdown();
}

int main()
{
	using namespace mc::gfx;
	HWND window = CreateWindowExW(0, L"STATIC", L"", 0, 0, 0, 0, 0, HWND_MESSAGE, nullptr, nullptr, nullptr);
	if (!window) return 2;
	const auto initial = reinterpret_cast<LONG_PTR>(&GameProc);
	const auto native = SetWindowLongPtrW(window, GWLP_WNDPROC, initial);
	if (!native) return 3;
	for (int cycle = 0; cycle < 4; ++cycle) {
		detached = false;
		auto *device = new ProxyD3D11Device9(nullptr, window, {}, 0, D3DDEVTYPE_HAL, 0);
		Check(!g_mainSlotBusy.exchange(true), "device slot still reserved");
		HookWindowOnce(window);
		g_mainDevice.store(device);
		SetWndProcFilter(&Filter);
		g_activeDev = device;
		device->SetOverlayCallbacks(nullptr, &StopDevice);
		mc::retained::g_installed = true;
		mc::retained::BindLeafCaptureDevice(device);
		mc::retained::g_pendingCount = 4;
		if (cycle == 1) {
			nextProc = reinterpret_cast<WNDPROC>(SetWindowLongPtrW(window, GWLP_WNDPROC,
				reinterpret_cast<LONG_PTR>(&OuterProc)));
			Check(nextProc == &hkGameWndProc, "unexpected inner proc");
		}
		filters = 0;
		Check(SendMessageW(window, kProbe, 0, 0) == 117, "lost game procedure");
		Check(filters == 1, "subclass chain lost or duplicated");
		if (cycle == 2) SetWindowLongPtrW(window, GWLP_WNDPROC, reinterpret_cast<LONG_PTR>(nextProc));
		auto *probe = new ProxyD3D11Device9(nullptr, nullptr, {}, 0, D3DDEVTYPE_HAL, 0);
		probe->Release();
		Check(!mc::g_processShuttingDown.load(), "probe release disables crash diagnostics");
		Check(g_mainDevice == device && g_activeDev == device, "probe changed primary");
		device->AddRef();
		Check(device->Release() == 1 && g_mainDevice == device, "premature detach");
		Check(g_hookedHwnd == window && GetWindowLongPtrW(window, GWLP_WNDPROC) != initial, "window not attached");
		{
			MainDeviceRef ref;
			Check(ref.dev == device && device->Release() == 1, "callback reference not retained");
			Check(g_activeDev == device && !detached, "detached during callback");
		}
		Check(!mc::g_processShuttingDown.load(), "release disables crash diagnostics on restart");
		Check(detached, "primary still visible while presenter is stopping");
		Check(g_mainDevice == nullptr, "bridge still publishes the released device");
		Check(g_activeDev == nullptr, "callbacks still reference the released device");
		Check(mc::retained::g_dev == nullptr, "leaf capture still references the released device");
		Check(mc::retained::g_installed, "process hooks discarded on device release");
		Check(mc::retained::g_pendingCount == 0, "stale draws on replacement device");
		const auto expected = cycle == 1 ? reinterpret_cast<LONG_PTR>(&OuterProc) : initial;
		Check(!g_mainSlotBusy.load() && !g_wndProcFilter && !g_hookedHwnd &&
		      GetWindowLongPtrW(window, GWLP_WNDPROC) == expected,
		      "window still routed to released device");
		Check(SendMessageW(window, kProbe, 0, 0) == 117 && filters == 1, "unexpected handling after detach");
		SetWindowTextW(window, L"forward");
		Check(GetWindowTextLengthW(window) == 7, "lost forwarding after detach");
		SetWindowTextW(window, L"");
		if (failures) break;
	}
	SetWindowLongPtrW(window, GWLP_WNDPROC, native);
	DestroyWindow(window);
	std::printf("device_lifetime failures=%d\n", failures);
	return failures != 0;
}
