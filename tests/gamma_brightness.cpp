// Copyright (c) 2026 Softik Inquisitor (https://t.me/softik_inquisitor). SPDX-License-Identifier: CC-BY-NC-SA-4.0 (see LICENSE).
// Regression test for Issue #16 (in-game brightness slider / SetGammaRamp broken in borderless,
// windowed, Arizona -window, Radmir clientside.dll, crashes.asi, and after Alt+Tab deactivation):
//   1. SwapchainGammaState identity/active/gen/upload transitions (real src/gfx/d3d11_gamma.h)
//   2. End-to-end WARP D3D11 R16G16B16A16_UNORM LUT upload + real VsBlit/PsBlitGamma pixel readback
//   3. ProxyD3D11Device9::SetGammaRamp / deactivation / window-mode contract check
#ifndef NOMINMAX
#define NOMINMAX
#endif
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <d3d9.h>
#include <d3d11.h>
#include <d3dcompiler.h>

#include <cmath>
#include <cstdarg>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <fstream>
#include <string>
#include <vector>

#pragma comment(lib, "d3d11.lib")
#pragma comment(lib, "d3dcompiler.lib")
#pragma comment(lib, "dxguid.lib")

#include "core/config.h"
#include "core/debug_diag.h"
#include "core/log.h"
#include "gfx/d3d11_gamma.h"
#include "gfx/d3d11_shaders.h"
#include "gfx/shader_cache.h"

namespace mc {

Config g_cfg{};
const char *PluginDir() { return ""; }
void LogInfo(const char *, ...) {}
void LogWarn(const char *fmt, ...)
{
	va_list ap; va_start(ap, fmt);
	fprintf(stderr, "  [LogWarn] "); vfprintf(stderr, fmt, ap); fprintf(stderr, "\n");
	va_end(ap);
}
void LogError(const char *fmt, ...)
{
	va_list ap; va_start(ap, fmt);
	fprintf(stderr, "  [LogError] "); vfprintf(stderr, fmt, ap); fprintf(stderr, "\n");
	va_end(ap);
}
DiagCounters &Diag() { static DiagCounters d{}; return d; }

namespace gfx {
bool ShaderCacheLookup(const char *, size_t, const char *, const char *, std::vector<uint8_t> &) { return false; }
void ShaderCacheStore(const char *, size_t, const char *, const char *, const std::vector<uint8_t> &) {}
void ShaderCacheFlush() {}
} // namespace gfx
} // namespace mc

#include "../src/gfx/d3d11_shaders.cpp"

namespace {

int g_fails = 0;

void Check(bool cond, const char *fmt, ...)
{
	if (!cond) {
		++g_fails;
		va_list ap; va_start(ap, fmt);
		fprintf(stderr, "[FAIL] "); vfprintf(stderr, fmt, ap); fprintf(stderr, "\n");
		va_end(ap);
	}
}

D3DGAMMARAMP MakePowRamp(float rPow, float gPow, float bPow)
{
	D3DGAMMARAMP r{};
	auto eval = [](int i, float p) -> WORD {
		const float v = powf(static_cast<float>(i) / 255.0f, p);
		const float c = (v < 0.0f) ? 0.0f : ((v > 1.0f) ? 1.0f : v);
		return static_cast<WORD>(c * 65535.0f + 0.5f);
	};
	for (int i = 0; i < 256; ++i) {
		r.red[i]   = eval(i, rPow);
		r.green[i] = eval(i, gPow);
		r.blue[i]  = eval(i, bPow);
	}
	return r;
}

void TestSwapchainGammaState()
{
	using namespace mc::gfx;
	SwapchainGammaState st{};
	Check(!st.IsActive(), "Fresh SwapchainGammaState must start inactive (DirectBB allowed)");

	const D3DGAMMARAMP ident = MakeIdentityGammaRamp();
	Check(IsIdentityGammaRamp(ident), "MakeIdentityGammaRamp must classify as identity");

	// Classic GTA:SA / crashes.asi default identity ramp uses (i << 8) [0..65280] and must keep DirectBb=true (#160).
	D3DGAMMARAMP hiByteIdent{};
	for (uint32_t i = 0u; i < 256u; ++i)
		hiByteIdent.red[i] = hiByteIdent.green[i] = hiByteIdent.blue[i] = static_cast<WORD>(i << 8u);
	Check(IsIdentityGammaRamp(hiByteIdent), "Classic D3D9 (i << 8) identity ramp must classify as identity");

	st.SetRamp(ident);
	Check(!st.IsActive(), "Identity ramp must keep IsActive()==false (zero-copy DirectBB)");
	D3DGAMMARAMP tmp{};
	Check(st.ConsumePendingUpload(tmp), "First SetRamp must publish gen=1");
	Check(!st.ConsumePendingUpload(tmp), "Second ConsumePendingUpload with no change must be no-op");

	const D3DGAMMARAMP bright = MakePowRamp(0.55f, 0.55f, 0.55f);
	Check(!IsIdentityGammaRamp(bright), "Bright ramp must classify as non-identity");
	st.SetRamp(bright);
	Check(st.IsActive(), "Bright ramp must activate PsBlitGamma");
	Check(st.MidRed8Relaxed() > 165u, "MidRed8Relaxed for bright ramp expected >165, got %u",
	      static_cast<unsigned>(st.MidRed8Relaxed()));
	Check(st.ConsumePendingUpload(tmp) && tmp.red[128] == bright.red[128],
	      "RenderThread must receive exact bright LUT on first ConsumePendingUpload");
	Check(!st.ConsumePendingUpload(tmp), "ConsumePendingUpload must not re-upload unchanged LUT");

	// Re-submitting identical ramp must not bump gen or trigger redundant GPU upload.
	const uint32_t genBefore = st.gen.load(std::memory_order_acquire);
	st.SetRamp(bright);
	Check(st.gen.load(std::memory_order_acquire) == genBefore, "Identical SetRamp must not bump gen");

	const D3DGAMMARAMP dark = MakePowRamp(1.8f, 1.8f, 1.8f);
	st.SetRamp(dark);
	Check(st.IsActive() && st.MidRed8Relaxed() < 90u, "Dark ramp expected active & mid<90, got %u",
	      static_cast<unsigned>(st.MidRed8Relaxed()));
	Check(st.ConsumePendingUpload(tmp) && tmp.red[128] == dark.red[128],
	      "RenderThread must receive exact dark LUT");

	st.SetRamp(ident);
	Check(!st.IsActive() && st.MidRed8Relaxed() == 128u, "Returning to identity must deactivate gamma blit");
}

void TestWarpGpuLut16Blit()
{
	ID3D11Device *dev = nullptr;
	ID3D11DeviceContext *ctx = nullptr;
	D3D_FEATURE_LEVEL fl = D3D_FEATURE_LEVEL_11_0;
	const HRESULT hr = D3D11CreateDevice(nullptr, D3D_DRIVER_TYPE_WARP, nullptr, 0,
	                                     &fl, 1, D3D11_SDK_VERSION, &dev, nullptr, &ctx);
	Check(SUCCEEDED(hr) && dev && ctx, "WARP D3D11CreateDevice failed (0x%08X)", static_cast<unsigned>(hr));
	if (!dev || !ctx) return;

	mc::gfx::FfpShaders sh{};
	Check(sh.Init(dev), "FfpShaders::Init failed on WARP");

	constexpr uint32_t W = 16u, H = 16u;
	D3D11_TEXTURE2D_DESC rtDesc{};
	rtDesc.Width = W; rtDesc.Height = H; rtDesc.MipLevels = 1; rtDesc.ArraySize = 1;
	rtDesc.Format = DXGI_FORMAT_B8G8R8A8_UNORM; rtDesc.SampleDesc.Count = 1;
	rtDesc.Usage = D3D11_USAGE_DEFAULT; rtDesc.BindFlags = D3D11_BIND_RENDER_TARGET;
	ID3D11Texture2D *rtTex = nullptr;
	ID3D11RenderTargetView *rtv = nullptr;
	dev->CreateTexture2D(&rtDesc, nullptr, &rtTex);
	dev->CreateRenderTargetView(rtTex, nullptr, &rtv);

	D3D11_TEXTURE2D_DESC stgDesc = rtDesc;
	stgDesc.Usage = D3D11_USAGE_STAGING; stgDesc.BindFlags = 0; stgDesc.CPUAccessFlags = D3D11_CPU_ACCESS_READ;
	ID3D11Texture2D *stgTex = nullptr;
	dev->CreateTexture2D(&stgDesc, nullptr, &stgTex);

	// Mid-gray BGRA8 source pixel (128,128,128,255)
	const uint32_t grayBgra = 0xFF808080u;
	D3D11_TEXTURE2D_DESC srcDesc{};
	srcDesc.Width = 1; srcDesc.Height = 1; srcDesc.MipLevels = 1; srcDesc.ArraySize = 1;
	srcDesc.Format = DXGI_FORMAT_B8G8R8A8_UNORM; srcDesc.SampleDesc.Count = 1;
	srcDesc.Usage = D3D11_USAGE_IMMUTABLE; srcDesc.BindFlags = D3D11_BIND_SHADER_RESOURCE;
	D3D11_SUBRESOURCE_DATA srcInit{ &grayBgra, 4u, 0u };
	ID3D11Texture2D *srcTex = nullptr;
	ID3D11ShaderResourceView *srcSrv = nullptr;
	dev->CreateTexture2D(&srcDesc, &srcInit, &srcTex);
	dev->CreateShaderResourceView(srcTex, nullptr, &srcSrv);

	// Exact m_blitSmp config (linear + clamp) used by D3D11Executor::BlitToBackbuffer
	D3D11_SAMPLER_DESC sd{};
	sd.Filter = D3D11_FILTER_MIN_MAG_MIP_LINEAR;
	sd.AddressU = sd.AddressV = sd.AddressW = D3D11_TEXTURE_ADDRESS_CLAMP;
	sd.MaxLOD = D3D11_FLOAT32_MAX;
	ID3D11SamplerState *smp = nullptr;
	dev->CreateSamplerState(&sd, &smp);

	// Exact UpdateGammaLut format: 256x1 DXGI_FORMAT_R16G16B16A16_UNORM
	ID3D11Texture2D *lutTex = nullptr;
	ID3D11ShaderResourceView *lutSrv = nullptr;
	D3D11_TEXTURE2D_DESC lutDesc{ 256u, 1u, 1u, 1u, DXGI_FORMAT_R16G16B16A16_UNORM, { 1u, 0u },
	                              D3D11_USAGE_DEFAULT, D3D11_BIND_SHADER_RESOURCE, 0u, 0u };
	uint16_t rgba16[256 * 4]{};
	mc::gfx::PackGammaLutRgba16(mc::gfx::MakeIdentityGammaRamp(), rgba16);
	D3D11_SUBRESOURCE_DATA lutInit{ rgba16, 256u * 8u, 0u };
	Check(SUCCEEDED(dev->CreateTexture2D(&lutDesc, &lutInit, &lutTex)) && lutTex,
	      "CreateTexture2D(R16G16B16A16_UNORM 256x1) failed");
	Check(SUCCEEDED(dev->CreateShaderResourceView(lutTex, nullptr, &lutSrv)) && lutSrv,
	      "CreateShaderResourceView for 16-bit gamma LUT failed");

	auto evalRamp = [&](const D3DGAMMARAMP &ramp, uint8_t &outR, uint8_t &outG, uint8_t &outB) {
		mc::gfx::PackGammaLutRgba16(ramp, rgba16);
		ctx->UpdateSubresource(lutTex, 0u, nullptr, rgba16, 256u * 8u, 0u);
		D3D11_VIEWPORT vp{ 0.0f, 0.0f, static_cast<float>(W), static_cast<float>(H), 0.0f, 1.0f };
		ctx->RSSetViewports(1, &vp);
		ctx->OMSetRenderTargets(1, &rtv, nullptr);
		ctx->IASetInputLayout(nullptr);
		ctx->IASetPrimitiveTopology(D3D11_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
		ctx->VSSetShader(sh.vsBlit, nullptr, 0);
		ctx->PSSetShader(sh.psBlitGamma, nullptr, 0);
		ID3D11ShaderResourceView *srvs[2] = { srcSrv, lutSrv };
		ID3D11SamplerState *smps[2] = { smp, smp };
		ctx->PSSetShaderResources(0, 2, srvs);
		ctx->PSSetSamplers(0, 2, smps);
		ctx->Draw(3, 0);

		ctx->CopyResource(stgTex, rtTex);
		D3D11_MAPPED_SUBRESOURCE m{};
		if (SUCCEEDED(ctx->Map(stgTex, 0, D3D11_MAP_READ, 0, &m))) {
			const auto *px = static_cast<const uint8_t *>(m.pData) + 8u * m.RowPitch + 8u * 4u;
			outB = px[0]; outG = px[1]; outR = px[2]; // BGRA8
			ctx->Unmap(stgTex, 0);
		}
	};

	uint8_t dr = 0, dg = 0, db = 0, ir = 0, ig = 0, ib = 0, br = 0, bg = 0, bb = 0;
	evalRamp(MakePowRamp(1.8f, 1.8f, 1.8f), dr, dg, db);
	evalRamp(mc::gfx::MakeIdentityGammaRamp(), ir, ig, ib);
	evalRamp(MakePowRamp(0.55f, 0.55f, 0.55f), br, bg, bb);
	Check(abs(static_cast<int>(ir) - 128) <= 1, "Identity 16-bit LUT must preserve 128 (got %u)", ir);
	Check(dr < 95u && br > 165u, "16-bit LUT PsBlitGamma failed monotonicity: dark=%u ident=%u bright=%u", dr, ir, br);

	// Verify per-channel R/G/B independence (R bright, G identity, B dark)
	uint8_t cr = 0, cg = 0, cb = 0;
	evalRamp(MakePowRamp(0.55f, 1.0f, 1.8f), cr, cg, cb);
	Check(cr > 165u && abs(static_cast<int>(cg) - 128) <= 1 && cb < 95u,
	      "Per-channel 16-bit LUT mismatch: got R=%u G=%u B=%u", cr, cg, cb);

	if (lutSrv) lutSrv->Release();
	if (lutTex) lutTex->Release();
	if (smp) smp->Release();
	if (srcSrv) srcSrv->Release();
	if (srcTex) srcTex->Release();
	if (stgTex) stgTex->Release();
	if (rtv) rtv->Release();
	if (rtTex) rtTex->Release();
	sh.Shutdown();
	ctx->Release();
	dev->Release();
}

void TestDeviceGammaContract()
{
	auto readAll = [](const char *path) -> std::string {
		std::ifstream f(path, std::ios::binary);
		if (!f) return {};
		return std::string((std::istreambuf_iterator<char>(f)), std::istreambuf_iterator<char>());
	};
	const std::string coreSrc = readAll("src/gfx/d3d11_device_core.cpp");
	const std::string offSrc  = readAll("src/gfx/d3d11_device_offscreen.cpp");
	Check(!coreSrc.empty() && !offSrc.empty(), "Failed to read d3d11_device_core.cpp / d3d11_device_offscreen.cpp");

	// Regression guard: SetGammaRamp must never discard brightness in windowed/borderless modes
	// (Arizona -window, Radmir clientside.dll, crashes.asi, Alt+Enter), and deactivation/window-mode
	// transitions must never reset swapchain-local gamma to identity.
	const size_t setGammaPos = coreSrc.find("ProxyD3D11Device9::SetGammaRamp(");
	Check(setGammaPos != std::string::npos, "ProxyD3D11Device9::SetGammaRamp not found");
	if (setGammaPos != std::string::npos) {
		const size_t nextFn = coreSrc.find("\nvoid ProxyD3D11Device9::", setGammaPos + 1u);
		const std::string body = coreSrc.substr(setGammaPos, nextFn - setGammaPos);
		Check(body.find("Windowed") == std::string::npos && body.find("m_extWindowed") == std::string::npos &&
		      body.find("m_userWindowed") == std::string::npos,
		      "SetGammaRamp must not reject windowed/borderless launchers (Issue #16)");
	}
	Check(coreSrc.find("ResetGammaRampToIdentity") == std::string::npos &&
	      offSrc.find("ResetGammaRampToIdentity") == std::string::npos,
	      "Swapchain-local gamma must not be clobbered to identity on Reset/Deactivate/WindowMode (Issue #16)");
}

} // namespace

int main()
{
	TestSwapchainGammaState();
	TestWarpGpuLut16Blit();
	TestDeviceGammaContract();
	if (g_fails == 0) {
		printf("gamma_brightness: PASS (SwapchainGammaState + WARP R16G16B16A16 LUT PsBlitGamma + Device gamma contract)\n");
		return 0;
	}
	fprintf(stderr, "gamma_brightness: FAILED (%d assertion(s))\n", g_fails);
	return 1;
}
