// Copyright (c) 2026 Softik Inquisitor (https://t.me/softik_inquisitor). SPDX-License-Identifier: CC-BY-NC-SA-4.0 (see LICENSE).
#include <cstdio>
#include "gfx/reset_dispatch.h"

namespace {
constexpr DWORD kResetFailure = 0xE0000042u;
enum class Fault { Before, During, After, None };

struct Device {
	mc::gfx::ResetDispatch reset;
	CRITICAL_SECTION cs{};
	bool multi;
	int calls = 0;

	explicit Device(bool enabled) : multi(enabled) { InitializeCriticalSection(&cs); }
	~Device() { DeleteCriticalSection(&cs); }

	__declspec(noinline) HRESULT Internal(Fault fault, HRESULT result)
	{
		reset.Begin();
		++calls;
		return reset.RunLocked(multi ? &cs : nullptr, [&] {
			if (fault == Fault::During) RaiseException(kResetFailure, 0, 0, nullptr);
			return result;
		});
	}

	bool Detour(Fault fault, HRESULT result, HRESULT &hr)
	{
		__try {
			if (fault == Fault::Before) RaiseException(kResetFailure, 0, 0, nullptr);
			const HRESULT inner = Internal(fault, result);
			if (fault == Fault::After) RaiseException(kResetFailure, 0, 0, nullptr);
			hr = SUCCEEDED(inner) ? S_FALSE : inner;
			return true;
		} __except (GetExceptionCode() == kResetFailure ? EXCEPTION_EXECUTE_HANDLER : EXCEPTION_CONTINUE_SEARCH) {
			return false;
		}
	}

	HRESULT Invoke(Fault fault, HRESULT result)
	{
		HRESULT hr = D3D_OK;
		const uint32_t seq = reset.sequence;
		const bool ok = Detour(fault, result, hr);
		if (reset.Resolve(seq, ok, hr)) return hr;
		return Internal(Fault::None, result);
	}
};
}

int main()
{
	int failures = 0;
	for (int enabled = 0; enabled < 2; ++enabled) {
		Device dev(enabled != 0);
		auto check = [&](Fault fault, HRESULT inner, HRESULT expected) {
			dev.calls = 0;
			const HRESULT hr = dev.Invoke(fault, inner);
			if (hr != expected || dev.calls != 1 || dev.cs.RecursionCount != 0) {
				std::printf("FAIL multi=%d phase=%d hr=%08lX expected=%08lX calls=%d depth=%ld\n",
				            enabled, static_cast<int>(fault), static_cast<unsigned long>(hr),
				            static_cast<unsigned long>(expected), dev.calls, dev.cs.RecursionCount);
				++failures;
			}
			while (dev.cs.RecursionCount > 0) LeaveCriticalSection(&dev.cs);
		};
		check(Fault::Before, D3D_OK, D3D_OK);
		check(Fault::After, D3D_OK, D3D_OK);
		check(Fault::During, D3D_OK, D3DERR_DEVICELOST);
		check(Fault::After, D3DERR_DEVICELOST, D3DERR_DEVICELOST);
		check(Fault::After, D3DERR_INVALIDCALL, D3DERR_INVALIDCALL);
		check(Fault::None, D3D_OK, S_FALSE);
		check(Fault::None, D3DERR_INVALIDCALL, D3DERR_INVALIDCALL);
		check(Fault::Before, D3DERR_DEVICELOST, D3DERR_DEVICELOST);
	}
	std::printf("Reset result: %d failures\n", failures);
	return failures != 0;
}
