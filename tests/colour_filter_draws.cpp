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
#include "gfx/d3d11_cmd_stream.h"
#include <cmath>
#include <cstdio>
#include <cstring>
#include <wrl/client.h>

namespace {
using mc::gfx::D3D11Executor;
using Microsoft::WRL::ComPtr;
constexpr UINT kW = 31, kH = 19;
struct Fixture {
	friend uint32_t Draw(Fixture, D3D11Executor &, ID3D11RenderTargetView *, const float (&)[3]);
};
template<class Filter, auto Execute, auto Replay, auto DrawCount, auto Frame>
struct Access {
	friend uint32_t Draw(Fixture, D3D11Executor &exec, ID3D11RenderTargetView *rtv, const float (&rgb)[3])
	{
		Filter cf{};
		cf.valid = true;
		memcpy(cf.kRgb, rgb, sizeof(rgb));
		++(exec.*Frame);
		exec.*Replay = true;
		exec.*DrawCount = 0;
		(exec.*Execute)(cf, rtv, kW, kH);
		return exec.*DrawCount;
	}
};
template struct Access<D3D11Executor::ColourFilterFold, &D3D11Executor::ExecuteFoldedColourFilter,
                       &D3D11Executor::m_inReplayExec, &D3D11Executor::m_curRepExtraDraws,
                       &D3D11Executor::m_curFrameSeq>;

bool TestFilter(D3D11Executor &exec, ID3D11Device *dev, ID3D11DeviceContext *ctx, DXGI_FORMAT fmt, UINT samples)
{
	D3D11_TEXTURE2D_DESC desc{ kW, kH, 1, 1, fmt, { samples, 0 }, D3D11_USAGE_DEFAULT, D3D11_BIND_RENDER_TARGET, 0, 0 };
	ComPtr<ID3D11Texture2D> target, resolved, staging;
	ComPtr<ID3D11RenderTargetView> rtv;
	if (FAILED(dev->CreateTexture2D(&desc, nullptr, &target)) ||
	    FAILED(dev->CreateRenderTargetView(target.Get(), nullptr, &rtv))) return false;
	desc.SampleDesc.Count = 1;
	desc.BindFlags = 0;
	if (samples > 1 && FAILED(dev->CreateTexture2D(&desc, nullptr, &resolved))) return false;
	desc.Usage = D3D11_USAGE_STAGING;
	desc.CPUAccessFlags = D3D11_CPU_ACCESS_READ;
	if (FAILED(dev->CreateTexture2D(&desc, nullptr, &staging))) return false;

	auto read = [&](uint32_t (&pixels)[kH][kW]) {
		if (resolved) ctx->ResolveSubresource(resolved.Get(), 0, target.Get(), 0, fmt);
		ctx->CopyResource(staging.Get(), resolved ? resolved.Get() : target.Get());
		D3D11_MAPPED_SUBRESOURCE map{};
		if (FAILED(ctx->Map(staging.Get(), 0, D3D11_MAP_READ, 0, &map))) return false;
		for (UINT y = 0; y < kH; ++y)
			memcpy(pixels[y], static_cast<const uint8_t *>(map.pData) + y * map.RowPitch, sizeof(pixels[y]));
		ctx->Unmap(staging.Get(), 0);
		return true;
	};

	// The folded path uploads min(1, sqrt(1+k)-1) and blends it twice, so the two-draw reference
	// must use exactly the same clamped coefficient. Case 2 (k = 3.5) pins the clamp: a is
	// saturated at 1.0, i.e. the filter multiplies by 4, not by 1+k.
	const float filters[2][3] = { { 2.42f, 0.48f, 0.19f }, { 3.50f, 0.20f, 0.20f } };
	bool ok = true;
	for (const auto &strength : filters) {
		float single[3]{};
		for (int c = 0; c < 3; ++c) {
			const float a = sqrtf(1.0f + strength[c]) - 1.0f;
			single[c] = (a > 1.0f) ? 1.0f : a;
		}
		for (const float red : { 0.0f, 0.09f, 0.24f, 0.72f }) {
			const float seed[4] = { red, 0.27f, 0.56f, 0.31f };
			ctx->ClearRenderTargetView(rtv.Get(), seed);
			const uint32_t draws = Draw(Fixture{}, exec, rtv.Get(), strength);
			uint32_t actual[kH][kW];
			if (!read(actual)) return false;

			ctx->ClearRenderTargetView(rtv.Get(), seed);
			const uint32_t first = Draw(Fixture{}, exec, rtv.Get(), single);
			uint32_t intermediate[kH][kW];
			if (!read(intermediate)) return false;
			const uint32_t second = Draw(Fixture{}, exec, rtv.Get(), single);
			uint32_t expected[kH][kW];
			if (!read(expected)) return false;
			const bool equal = memcmp(actual, expected, sizeof(actual)) == 0;
			const bool bothBlended = memcmp(expected, intermediate, sizeof(expected)) != 0;
			if (!equal || !bothBlended || draws != 1u || first != 1u || second != 1u) {
				printf("FAIL format=%u MSAA=%u k=%.2f seed=%.2f pixels=%d bothBlended=%d calls=%u/%u/%u\n",
				       static_cast<unsigned>(fmt), samples, strength[0], red, equal, bothBlended,
				       draws, first, second);
				ok = false;
			}
		}
	}
	return ok;
}
}

int main(int argc, char **)
{
	ComPtr<ID3D11Device> dev;
	ComPtr<ID3D11DeviceContext> ctx;
	const auto type = argc > 1 ? D3D_DRIVER_TYPE_HARDWARE : D3D_DRIVER_TYPE_WARP;
	if (FAILED(D3D11CreateDevice(nullptr, type, nullptr, D3D11_CREATE_DEVICE_BGRA_SUPPORT, nullptr, 0,
	                            D3D11_SDK_VERSION, &dev, nullptr, &ctx))) return 2;
	auto *exec = new D3D11Executor;
	unsigned tested = 0;
	bool ok = exec->Init(dev.Get(), ctx.Get());
	if (ok) {
		for (const auto fmt : { DXGI_FORMAT_R8G8B8A8_UNORM, DXGI_FORMAT_B8G8R8A8_UNORM })
			for (const UINT samples : { 1u, 2u, 4u, 8u }) {
				UINT levels = 0;
				if (samples == 1 || (SUCCEEDED(dev->CheckMultisampleQualityLevels(fmt, samples, &levels)) && levels != 0)) {
					ok = TestFilter(*exec, dev.Get(), ctx.Get(), fmt, samples) && ok;
					++tested;
				}
			}
	}
	exec->Shutdown();
	delete exec;
	printf("colour_filter_draws: %s (%u format/sample combinations)\n", ok ? "PASS" : "FAIL", tested);
	return ok ? 0 : 1;
}
