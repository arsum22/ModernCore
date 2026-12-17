// Copyright (c) 2026 Softik Inquisitor (https://t.me/softik_inquisitor). SPDX-License-Identifier: CC-BY-NC-SA-4.0 (see LICENSE).
// Regression test for GitHub Issue #15 (grey screen, ms grey flashes & OSD/chat flicker):
//   Suite 1: Windows Volume OSD FSE thrashing & false VSync-lock escalation
//   Suite 2: Chat/UI hover OS cursor flicker hysteresis
//   Suite 3: MSAA + progressive downscale StretchRect + ColourFilter + Replay offscreen blur (policy + WARP GPU)
//   Suite 4: Graphics settings / MSAA / resolution Reset stale views & HBAO target cleanup (WARP GPU + contract)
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
#include <sstream>
#include <string>
#include <vector>

#pragma comment(lib, "d3d11.lib")
#pragma comment(lib, "d3dcompiler.lib")
#pragma comment(lib, "dxguid.lib")

#include "core/config.h"
#include "core/debug_diag.h"
#include "core/log.h"
#include "gfx/d3d11_shaders.h"
#include "gfx/hbao_pass.h"
#include "gfx/presenter_pace_policy.h"
#include "gfx/shader_cache.h"
#include "gfx/stretch_liveness_policy.h"
#include "gfx/window_focus_policy.h"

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

// Pull in REAL ModernCore shaders & HbaoPass (live compile on WARP, zero GTA memory access).
#include "../src/gfx/d3d11_shaders.cpp"
#include "../src/gfx/hbao_pass.cpp"

namespace {

int g_fails = 0;

void Check(bool cond, const char *fmt, ...)
{
	if (!cond) {
		++g_fails;
		va_list ap;
		va_start(ap, fmt);
		fprintf(stderr, "[FAIL] ");
		vfprintf(stderr, fmt, ap);
		fprintf(stderr, "\n");
		va_end(ap);
	}
}

std::string ReadText(const char *path)
{
	std::ifstream f(path, std::ios::binary);
	if (!f) return {};
	std::ostringstream ss;
	ss << f.rdbuf();
	return ss.str();
}

struct Bgra8 { uint8_t b, g, r, a; };

bool ReadbackBgra(ID3D11Device *dev, ID3D11DeviceContext *ctx, ID3D11Texture2D *src,
                  uint32_t w, uint32_t h, std::vector<Bgra8> &out)
{
	D3D11_TEXTURE2D_DESC td{};
	src->GetDesc(&td);
	ID3D11Texture2D *copySrc = src;
	ID3D11Texture2D *resolved = nullptr;
	if (td.SampleDesc.Count > 1u) {
		D3D11_TEXTURE2D_DESC rd{ w, h, 1u, 1u, td.Format, { 1u, 0u }, D3D11_USAGE_DEFAULT, 0u, 0u, 0u };
		if (FAILED(dev->CreateTexture2D(&rd, nullptr, &resolved)) || !resolved) return false;
		ctx->ResolveSubresource(resolved, 0u, src, 0u, td.Format);
		copySrc = resolved;
	}
	D3D11_TEXTURE2D_DESC sd{ w, h, 1u, 1u, td.Format, { 1u, 0u }, D3D11_USAGE_STAGING, 0u, D3D11_CPU_ACCESS_READ, 0u };
	ID3D11Texture2D *stg = nullptr;
	if (FAILED(dev->CreateTexture2D(&sd, nullptr, &stg)) || !stg) {
		if (resolved) resolved->Release();
		return false;
	}
	ctx->CopyResource(stg, copySrc);
	D3D11_MAPPED_SUBRESOURCE ms{};
	const HRESULT hr = ctx->Map(stg, 0u, D3D11_MAP_READ, 0u, &ms);
	bool ok = false;
	if (SUCCEEDED(hr) && ms.pData) {
		out.resize(static_cast<size_t>(w) * h);
		for (uint32_t y = 0; y < h; ++y) {
			memcpy(out.data() + static_cast<size_t>(y) * w,
			       static_cast<const uint8_t *>(ms.pData) + static_cast<size_t>(y) * ms.RowPitch,
			       static_cast<size_t>(w) * 4u);
		}
		ctx->Unmap(stg, 0u);
		ok = true;
	}
	stg->Release();
	if (resolved) resolved->Release();
	return ok;
}

void TestSuite1_VolumeOsdFseAndVsyncLock()
{
	using namespace mc::gfx;

	// 1A: External OSD drop while focused (want=true, wasFse=true, actualDxgiFse=false) must yield, not fight DWM.
	const FseSyncAction osdAct = WindowFocusState::DecideFseAction(true, true, false);
	Check(osdAct == FseSyncAction::kYieldExternalOverlay,
	      "Suite 1A: external OSD drop must return kYieldExternalOverlay (got=%u)", static_cast<unsigned>(osdAct));

	// Preserve #25 Alt+Tab & normal FSE transitions.
	Check(WindowFocusState::DecideFseAction(false, true, false) == FseSyncAction::kCleanupImplicitExit,
	      "Suite 1A: #25 implicit exit while unfocused must remain kCleanupImplicitExit");
	Check(WindowFocusState::DecideFseAction(true, false, false) == FseSyncAction::kEnterFse,
	      "Suite 1A: fresh FSE entry after cooldown/restore must remain kEnterFse");
	Check(WindowFocusState::DecideFseAction(false, true, true) == FseSyncAction::kExitFse,
	      "Suite 1A: explicit FSE exit must remain kExitFse");
	Check(WindowFocusState::DecideFseAction(true, true, true) == FseSyncAction::kNone,
	      "Suite 1A: steady FSE must remain kNone");

	// 1B: Exponential backoff tracker for external FSE drops.
	FseExternalDropState drop{};
	const uint64_t t0 = 100000ull;
	Check(drop.OnExternalDrop(t0) == 6000ull, "Suite 1B: 1st OSD drop backoff must be 6000 ms");
	Check(drop.IsCoolingDown(t0 + 3000ull), "Suite 1B: must remain in cooldown during 3s Volume OSD");
	Check(!drop.IsCoolingDown(t0 + 6000ull), "Suite 1B: cooldown must expire at +6000 ms");
	Check(drop.OnReentryFailed(t0 + 6000ull) == 12000ull, "Suite 1B: 2nd consecutive failure must double to 12000 ms");
	Check(drop.OnReentryFailed(t0 + 18000ull) == 24000ull, "Suite 1B: 3rd consecutive failure must double to 24000 ms");
	Check(drop.OnReentryFailed(t0 + 42000ull) == 30000ull, "Suite 1B: 4th consecutive failure must clamp at 30000 ms");
	drop.OnFseEntered(t0 + 80000ull);
	Check(!drop.overlayActive, "Suite 1B: entering FSE clears overlayActive");
	drop.OnStableTick(t0 + 95000ull, true);
	Check(drop.consecutiveDrops == 0u, "Suite 1B: 15s stable FSE must reset consecutive drop streak");
	Check(drop.OnExternalDrop(t0 + 100000ull) == 6000ull, "Suite 1B: post-stable drop starts fresh at 6000 ms");

	// 1C: False VSync-lock escalation must be suppressed while externalOverlayActive == true (preserving #6 when false).
	VsyncLockRecoveryState vrec{};
	VsyncLockSample s{};
	s.monHz          = 60u;
	s.renderFps      = 60.0f;
	s.emaPresMs      = 14.0f;
	s.lastGpuMs      = 2.0f;
	s.focused        = true;
	s.allowTearing   = true;
	s.swapHasTearing = true;
	s.cameraInterp   = true;
	s.externalOverlayActive = true;
	for (uint32_t i = 0; i < 12u; ++i) {
		s.nowMs = 20000ull + i * 500ull;
		Check(vrec.Evaluate(s) == VsyncRecoverAction::kNone,
		      "Suite 1C: externalOverlayActive must suppress false VSync-lock recovery (window %u)", i);
	}
	Check(vrec.lockedWindows == 0u && vrec.stage == 0u,
	      "Suite 1C: externalOverlayActive must keep lockedWindows=0 and stage=0");

	// Verify #6 still recovers normally when externalOverlayActive == false.
	s.externalOverlayActive = false;
	VsyncRecoverAction trig = VsyncRecoverAction::kNone;
	for (uint32_t i = 0; i < 6u; ++i) {
		s.nowMs = 40000ull + i * 500ull;
		trig = vrec.Evaluate(s);
	}
	Check(trig == VsyncRecoverAction::kRefreshSwapChain,
	      "Suite 1C: #6 real VSync lock without overlay must still trigger Stage 1 refresh");
}

void TestSuite2_ChatHoverCursorHysteresis()
{
	using mc::gfx::OsCursorOverlayState;

	OsCursorOverlayState cur{};
	// Active OS cursor on chat open -> never blit software cursor.
	Check(!cur.Update(true, true, 0x1001u), "Suite 2: active OS arrow cursor must skip software blit");
	Check(cur.PollIntervalMs() == OsCursorOverlayState::kSteadyPollMs,
	      "Suite 2: active OS cursor should use 32ms steady poll interval");

	// Rapid chat hover cursor handle churn + transient null handles / single !CURSOR_SHOWING glitch.
	Check(!cur.Update(true, true, 0x1002u), "Suite 2: Arrow -> IBeam swap must skip blit");
	Check(!cur.Update(true, true, 0u),      "Suite 2: transient null hCursor poll #1 must not flicker blit");
	Check(!cur.Update(true, true, 0u),      "Suite 2: transient null hCursor poll #2 must not flicker blit");
	Check(!cur.Update(true, true, 0u),      "Suite 2: transient null hCursor poll #3 must not flicker blit");
	Check(!cur.Update(true, true, 0x1003u), "Suite 2: Hand cursor restores streak");
	Check(!cur.Update(true, false, 0u),     "Suite 2: transient !CURSOR_SHOWING poll #1 must not flicker blit");
	Check(!cur.Update(true, false, 0u),     "Suite 2: transient !CURSOR_SHOWING poll #2 must not flicker blit");
	Check(!cur.Update(true, false, 0u),     "Suite 2: transient !CURSOR_SHOWING poll #3 must not flicker blit");
	Check(!cur.Update(true, true, 0x1001u), "Suite 2: returning to Arrow keeps software blit disabled");

	// Sustained hidden OS cursor (4 consecutive !CURSOR_SHOWING polls) must cleanly enable software cursor fallback.
	for (uint32_t i = 0; i < 3u; ++i)
		Check(!cur.Update(true, false, 0u), "Suite 2: hidden poll %u still within debounce window", i + 1u);
	Check(cur.Update(true, false, 0u), "Suite 2: 4th consecutive hidden poll must enable software blit fallback");
	Check(cur.PollIntervalMs() == OsCursorOverlayState::kFallbackPollMs,
	      "Suite 2: fallback mode must use 16ms fast recovery poll interval");

	// Immediate recovery on first frame OS cursor returns.
	Check(!cur.Update(true, true, 0x1004u), "Suite 2: OS cursor return must immediately disable software blit");

	// Fresh state with no OS cursor from frame 0 (e.g. game menu software cursor) must blit immediately.
	cur.OnCursorHidden();
	Check(cur.Update(true, false, 0u), "Suite 2: frame-0 D3D9-only software cursor must blit without delay");
}

void TestSuite3_MsaaStretchAndColourFilter(ID3D11Device *dev, ID3D11DeviceContext *ctx)
{
	using namespace mc::gfx;

	// 3A: Pure StretchTransferMode classification invariants.
	Check(ClassifyStretchTransfer(4, 1, 1920, 1080, 1920, 1080, 1920, 1080, 1920, 1080, false, false, true, false, true)
	      == StretchTransferMode::kResolveDirect,
	      "Suite 3A: MSAA 4x -> 1x exact 1:1 must use kResolveDirect");
	Check(ClassifyStretchTransfer(2, 1, 1920, 1080, 960, 540, 1920, 1080, 960, 540, false, false, true, true, true)
	      == StretchTransferMode::kResolveThenBlit,
	      "Suite 3A: MSAA 2x -> 1x downscale must use kResolveThenBlit");
	Check(ClassifyStretchTransfer(2, 1, 1920, 1080, 2048, 2048, 1920, 1080, 1920, 1080, false, true, true, false, false)
	      == StretchTransferMode::kResolveThenCopy,
	      "Suite 3A: MSAA 2x -> 1x sub-rect without dstRtv must use kResolveThenCopy");
	Check(ClassifyStretchTransfer(1, 4, 1920, 1080, 1920, 1080, 1920, 1080, 1920, 1080, false, false, true, false, true)
	      == StretchTransferMode::kShaderBlit,
	      "Suite 3A: 1x -> MSAA 4x must use kShaderBlit (never illegal CopySubresourceRegion)");

	// 3B: Chained progressive downscale liveness propagation (MAIN -> T1 960x540 -> T2 480x270).
	const void *mainTex = reinterpret_cast<const void *>(static_cast<uintptr_t>(0x1000u));
	const void *t1Tex   = reinterpret_cast<const void *>(static_cast<uintptr_t>(0x2000u));
	const void *t2Tex   = reinterpret_cast<const void *>(static_cast<uintptr_t>(0x3000u));
	const void *deadTex = reinterpret_cast<const void *>(static_cast<uintptr_t>(0x4000u));
	StretchLivenessNode nodes[3]{
		{ 100u, mainTex, t1Tex,   true, false, false },
		{ 200u, t1Tex,   t2Tex,   true, true,  true  }, // MAIN samples T2
		{ 300u, mainTex, deadTex, true, false, false },
	};
	uint32_t liveOffs[16]{}, deadOffs[16]{};
	uint32_t liveCnt = 0u, deadCnt = 0u;
	bool repBindsMain = false, simBindsMain = false;
	PropagateStretchLiveness(nodes, 3u, mainTex, liveOffs, 16u, liveCnt, deadOffs, 16u, deadCnt, repBindsMain, simBindsMain);
	Check(liveCnt == 2u && liveOffs[0] == 100u && liveOffs[1] == 200u,
	      "Suite 3B: chained progressive downscale must mark BOTH upstream MAIN->T1 and T1->T2 live (cnt=%u, offs=%u,%u)",
	      liveCnt, liveOffs[0], liveOffs[1]);
	Check(repBindsMain && simBindsMain,
	      "Suite 3B: chained scaled stretch from MAIN must set replayBindsMainAsSrv & bindsMainAsSrv");
	Check(deadCnt == 1u && deadOffs[0] == 300u,
	      "Suite 3B: unreferenced MAIN->DeadTex must remain dead");

	// 3C: Real WARP GPU proof of MSAA 4x -> Resolve -> 64x64 -> 32x32 -> 16x16 progressive downscale + ColourFilter w/ nullptr DSV.
	FfpShaders shaders{};
	Check(shaders.Init(dev), "Suite 3C: FfpShaders::Init must succeed on WARP");
	if (!shaders.vsBlitRect || !shaders.psBlit || !shaders.vsBlit || !shaders.psSolid) return;

	auto createTex = [&](UINT w, UINT h, UINT samples, UINT bind, ID3D11Texture2D **tex,
	                     ID3D11RenderTargetView **rtv, ID3D11ShaderResourceView **srv) {
		D3D11_TEXTURE2D_DESC td{ w, h, 1u, 1u, DXGI_FORMAT_B8G8R8A8_UNORM, { samples, 0u }, D3D11_USAGE_DEFAULT, bind, 0u, 0u };
		dev->CreateTexture2D(&td, nullptr, tex);
		if (rtv && *tex) dev->CreateRenderTargetView(*tex, nullptr, rtv);
		if (srv && *tex) dev->CreateShaderResourceView(*tex, nullptr, srv);
	};

	ID3D11Texture2D *msaaTex = nullptr, *resTex = nullptr, *halfTex = nullptr, *qtrTex = nullptr;
	ID3D11RenderTargetView *msaaRtv = nullptr, *halfRtv = nullptr, *qtrRtv = nullptr, *resRtv = nullptr;
	ID3D11ShaderResourceView *resSrv = nullptr, *halfSrv = nullptr, *qtrSrv = nullptr;
	createTex(64, 64, 4, D3D11_BIND_RENDER_TARGET, &msaaTex, &msaaRtv, nullptr);
	createTex(64, 64, 1, D3D11_BIND_RENDER_TARGET | D3D11_BIND_SHADER_RESOURCE, &resTex, &resRtv, &resSrv);
	createTex(32, 32, 1, D3D11_BIND_RENDER_TARGET | D3D11_BIND_SHADER_RESOURCE, &halfTex, &halfRtv, &halfSrv);
	createTex(16, 16, 1, D3D11_BIND_RENDER_TARGET | D3D11_BIND_SHADER_RESOURCE, &qtrTex, &qtrRtv, &qtrSrv);

	const float green[4] = { 0.20f, 0.80f, 0.30f, 1.0f };
	ctx->ClearRenderTargetView(msaaRtv, green);
	ctx->ResolveSubresource(resTex, 0u, msaaTex, 0u, DXGI_FORMAT_B8G8R8A8_UNORM);

	const float fullUv[8] = { 0.0f, 0.0f, 1.0f, 1.0f, 0.0f, 0.0f, 0.0f, 0.0f };
	D3D11_BUFFER_DESC cbd{ sizeof(fullUv), D3D11_USAGE_IMMUTABLE, D3D11_BIND_CONSTANT_BUFFER, 0, 0, 0 };
	D3D11_SUBRESOURCE_DATA csd{ fullUv, 0, 0 };
	ID3D11Buffer *cbFull = nullptr;
	dev->CreateBuffer(&cbd, &csd, &cbFull);

	D3D11_SAMPLER_DESC sd{};
	sd.Filter = D3D11_FILTER_MIN_MAG_MIP_LINEAR;
	sd.AddressU = sd.AddressV = sd.AddressW = D3D11_TEXTURE_ADDRESS_CLAMP;
	sd.MaxLOD = D3D11_FLOAT32_MAX;
	ID3D11SamplerState *smpLin = nullptr;
	dev->CreateSamplerState(&sd, &smpLin);

	D3D11_BLEND_DESC bd{};
	bd.RenderTarget[0].RenderTargetWriteMask = D3D11_COLOR_WRITE_ENABLE_ALL;
	ID3D11BlendState *bsCopy = nullptr;
	dev->CreateBlendState(&bd, &bsCopy);

	D3D11_BLEND_DESC cfbd{};
	cfbd.RenderTarget[0].BlendEnable = TRUE;
	cfbd.RenderTarget[0].SrcBlend = D3D11_BLEND_DEST_COLOR;
	cfbd.RenderTarget[0].DestBlend = D3D11_BLEND_ONE;
	cfbd.RenderTarget[0].BlendOp = D3D11_BLEND_OP_ADD;
	cfbd.RenderTarget[0].SrcBlendAlpha = D3D11_BLEND_ZERO;
	cfbd.RenderTarget[0].DestBlendAlpha = D3D11_BLEND_ONE;
	cfbd.RenderTarget[0].BlendOpAlpha = D3D11_BLEND_OP_ADD;
	cfbd.RenderTarget[0].RenderTargetWriteMask = D3D11_COLOR_WRITE_ENABLE_RED | D3D11_COLOR_WRITE_ENABLE_GREEN | D3D11_COLOR_WRITE_ENABLE_BLUE;
	ID3D11BlendState *bsCf = nullptr;
	dev->CreateBlendState(&cfbd, &bsCf);

	D3D11_DEPTH_STENCIL_DESC dsd{};
	ID3D11DepthStencilState *dsOff = nullptr;
	dev->CreateDepthStencilState(&dsd, &dsOff);
	D3D11_RASTERIZER_DESC rsd{};
	rsd.FillMode = D3D11_FILL_SOLID; rsd.CullMode = D3D11_CULL_NONE;
	ID3D11RasterizerState *rsNoCull = nullptr;
	dev->CreateRasterizerState(&rsd, &rsNoCull);

	auto blit = [&](ID3D11RenderTargetView *dstRtv, UINT w, UINT h, ID3D11ShaderResourceView *srcSrv) {
		ID3D11ShaderResourceView *nullSrv = nullptr;
		const float bf[4] = {};
		D3D11_VIEWPORT vp{ 0.0f, 0.0f, static_cast<float>(w), static_cast<float>(h), 0.0f, 1.0f };
		ctx->OMSetRenderTargets(1u, &dstRtv, nullptr);
		ctx->RSSetViewports(1u, &vp);
		ctx->IASetInputLayout(nullptr);
		ctx->IASetPrimitiveTopology(D3D11_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
		ctx->VSSetShader(shaders.vsBlitRect, nullptr, 0);
		ctx->VSSetConstantBuffers(0u, 1u, &cbFull);
		ctx->PSSetShader(shaders.psBlit, nullptr, 0);
		ctx->PSSetShaderResources(0u, 1u, &srcSrv);
		ctx->PSSetSamplers(0u, 1u, &smpLin);
		ctx->OMSetBlendState(bsCopy, bf, 0xFFFFFFFFu);
		ctx->OMSetDepthStencilState(dsOff, 0u);
		ctx->RSSetState(rsNoCull);
		ctx->Draw(3u, 0u);
		ctx->PSSetShaderResources(0u, 1u, &nullSrv);
	};

	// Progressive downscale: 64x64 (resolved from MSAA 4x) -> 32x32 -> 16x16.
	blit(halfRtv, 32u, 32u, resSrv);
	blit(qtrRtv, 16u, 16u, halfSrv);
	std::vector<Bgra8> qtrPx;
	Check(ReadbackBgra(dev, ctx, qtrTex, 16u, 16u, qtrPx) && !qtrPx.empty(),
	      "Suite 3C: readback of 16x16 progressive downscale target must succeed");
	if (!qtrPx.empty()) {
		const Bgra8 p = qtrPx[8u * 16u + 8u];
		Check(p.r >= 45 && p.r <= 58 && p.g >= 198 && p.g <= 210 && p.b >= 70 && p.b <= 84,
		      "Suite 3C: MSAA 4x -> 32x32 -> 16x16 pixel must preserve green (got RGB=%u,%u,%u)", p.r, p.g, p.b);
	}

	// 1x -> MSAA 4x shader blit proof.
	const float orange[4] = { 0.80f, 0.40f, 0.10f, 1.0f };
	ctx->ClearRenderTargetView(halfRtv, orange);
	blit(msaaRtv, 64u, 64u, halfSrv);
	std::vector<Bgra8> msPx;
	Check(ReadbackBgra(dev, ctx, msaaTex, 64u, 64u, msPx) && !msPx.empty(),
	      "Suite 3C: readback of 1x -> MSAA 4x blit must succeed");
	if (!msPx.empty()) {
		const Bgra8 p = msPx[32u * 64u + 32u];
		Check(p.r >= 198 && p.r <= 210 && p.g >= 96 && p.g <= 108 && p.b >= 20 && p.b <= 32,
		      "Suite 3C: 1x -> MSAA 4x blit must preserve orange (got RGB=%u,%u,%u)", p.r, p.g, p.b);
	}

	// ColourFilter fold onto 1x RTV with nullptr DSV (while MSAA 4x DSV exists): must modulate cleanly!
	const float cfVal[8] = { 0.50f, 0.25f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f };
	D3D11_BUFFER_DESC cfCbd{ sizeof(cfVal), D3D11_USAGE_IMMUTABLE, D3D11_BIND_CONSTANT_BUFFER, 0, 0, 0 };
	D3D11_SUBRESOURCE_DATA cfCsd{ cfVal, 0, 0 };
	ID3D11Buffer *cbCf = nullptr;
	dev->CreateBuffer(&cfCbd, &cfCsd, &cbCf);
	const float baseCol[4] = { 0.40f, 0.40f, 0.40f, 1.0f };
	ctx->ClearRenderTargetView(resRtv, baseCol);
	const float bf0[4] = {};
	D3D11_VIEWPORT vp64{ 0.0f, 0.0f, 64.0f, 64.0f, 0.0f, 1.0f };
	ctx->OMSetRenderTargets(1u, &resRtv, nullptr);
	ctx->RSSetViewports(1u, &vp64);
	ctx->IASetInputLayout(nullptr);
	ctx->IASetPrimitiveTopology(D3D11_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
	ctx->VSSetShader(shaders.vsBlit, nullptr, 0);
	ctx->PSSetShader(shaders.psSolid, nullptr, 0);
	ctx->PSSetConstantBuffers(0u, 1u, &cbCf);
	ctx->OMSetBlendState(bsCf, bf0, 0xFFFFFFFFu);
	ctx->OMSetDepthStencilState(dsOff, 0u);
	ctx->RSSetState(rsNoCull);
	ctx->Draw(3u, 0u);
	std::vector<Bgra8> cfPx;
	Check(ReadbackBgra(dev, ctx, resTex, 64u, 64u, cfPx) && !cfPx.empty(),
	      "Suite 3C: readback of folded ColourFilter target must succeed");
	if (!cfPx.empty()) {
		const Bgra8 p = cfPx[32u * 64u + 32u];
		// R: 0.4*(1+0.5)=0.6 (~153), G: 0.4*(1+0.25)=0.5 (~128), B: 0.4 (~102)
		Check(p.r >= 148 && p.r <= 158 && p.g >= 122 && p.g <= 133 && p.b >= 97 && p.b <= 107,
		      "Suite 3C: folded ColourFilter with nullptr DSV must yield RGB~(153,128,102) (got=%u,%u,%u)", p.r, p.g, p.b);
	}

	auto rel = [](auto *&p) { if (p) { p->Release(); p = nullptr; } };
	rel(cbCf); rel(rsNoCull); rel(dsOff); rel(bsCf); rel(bsCopy); rel(smpLin); rel(cbFull);
	rel(qtrSrv); rel(qtrRtv); rel(qtrTex);
	rel(halfSrv); rel(halfRtv); rel(halfTex);
	rel(resSrv); rel(resRtv); rel(resTex);
	rel(msaaRtv); rel(msaaTex);
	shaders.Shutdown();

	// 3D: Source-level contract checks ensuring executor wiring stays intact.
	const std::string hudCache  = ReadText("src/gfx/d3d11_hud_cache.cpp");
	const std::string cmdStream = ReadText("src/gfx/d3d11_cmd_stream.cpp");
	const std::string execInit  = ReadText("src/gfx/d3d11_exec_init.cpp");
	Check(hudCache.find("OMSetRenderTargets(1, &targetRtv, m_curDsv)") == std::string::npos,
	      "Suite 3D: ExecuteFoldedColourFilter/CompositeHudLayer must never pass m_curDsv when drawing");
	Check(cmdStream.find("if (handledMsaa) break;") == std::string::npos,
	      "Suite 3D: CmdOp::StretchRect must not break early on handledMsaa before smallOff tracking");
	Check(execInit.find("PropagateStretchLiveness(") != std::string::npos,
	      "Suite 3D: AnalyzeMainTarget must use PropagateStretchLiveness() before populating liveStretchOffs");
}

void TestSuite4_ResetStaleViewsAndHbao(ID3D11Device *dev, ID3D11DeviceContext *ctx)
{
	using mc::gfx::HbaoPass;

	HbaoPass hbao{};
	Check(hbao.Init(dev), "Suite 4A: HbaoPass::Init must succeed on WARP");

	D3DMATRIX proj{};
	proj._11 = 1.5f; proj._22 = 2.0f; proj._33 = 1.0002f; proj._34 = 1.0f; proj._43 = -0.2f;

	auto runHbaoPass = [&](UINT w, UINT h, UINT samples, uint32_t quality, const char *tag) {
		const bool isMs = (samples > 1u);
		D3D11_TEXTURE2D_DESC cd{ w, h, 1u, 1u, DXGI_FORMAT_B8G8R8A8_UNORM, { samples, 0u },
		                         D3D11_USAGE_DEFAULT, D3D11_BIND_RENDER_TARGET, 0u, 0u };
		D3D11_TEXTURE2D_DESC dd{ w, h, 1u, 1u, DXGI_FORMAT_R32_TYPELESS, { samples, 0u },
		                         D3D11_USAGE_DEFAULT, D3D11_BIND_DEPTH_STENCIL | D3D11_BIND_SHADER_RESOURCE, 0u, 0u };
		ID3D11Texture2D *cTex = nullptr, *dTex = nullptr;
		ID3D11RenderTargetView *cRtv = nullptr;
		ID3D11DepthStencilView *dDsv = nullptr;
		ID3D11ShaderResourceView *dSrv = nullptr;
		dev->CreateTexture2D(&cd, nullptr, &cTex);
		dev->CreateTexture2D(&dd, nullptr, &dTex);
		if (cTex) dev->CreateRenderTargetView(cTex, nullptr, &cRtv);
		if (dTex) {
			D3D11_DEPTH_STENCIL_VIEW_DESC dsvd{ DXGI_FORMAT_D32_FLOAT, isMs ? D3D11_DSV_DIMENSION_TEXTURE2DMS : D3D11_DSV_DIMENSION_TEXTURE2D, 0u, {} };
			dev->CreateDepthStencilView(dTex, &dsvd, &dDsv);
			D3D11_SHADER_RESOURCE_VIEW_DESC dsrvd{ DXGI_FORMAT_R32_FLOAT, isMs ? D3D11_SRV_DIMENSION_TEXTURE2DMS : D3D11_SRV_DIMENSION_TEXTURE2D, {} };
			if (!isMs) dsrvd.Texture2D.MipLevels = 1u;
			dev->CreateShaderResourceView(dTex, &dsrvd, &dSrv);
		}
		Check(cRtv && dDsv && dSrv, "Suite 4A[%s]: failed to create test targets (%ux%u MSAA %ux)", tag, w, h, samples);
		if (cRtv && dDsv && dSrv) {
			const float skyBlue[4] = { 0.40f, 0.60f, 0.80f, 1.0f };
			ctx->ClearRenderTargetView(cRtv, skyBlue);
			ctx->ClearDepthStencilView(dDsv, D3D11_CLEAR_DEPTH, 0.02f, 0u);
			const D3DVIEWPORT9 vp{ 0u, 0u, w, h, 0.0f, 1.0f };
			hbao.Apply(ctx, cRtv, dDsv, dSrv, vp, w, h, proj, 1.0f, quality, 200.0f, false);
			std::vector<Bgra8> px;
			Check(ReadbackBgra(dev, ctx, cTex, w, h, px) && !px.empty(),
			      "Suite 4A[%s]: HBAO output readback must succeed", tag);
			if (!px.empty()) {
				const Bgra8 p = px[(h / 2u) * w + (w / 2u)];
				// Flat depth plane has AO ~ 1.0, so color stays close to skyBlue (102, 153, 204), never grey/black!
				Check(p.r >= 70 && p.g >= 110 && p.b >= 150 && p.b > p.r + 40,
				      "Suite 4A[%s]: HBAO after MSAA/res reset must keep clean skyBlue (got RGB=%u,%u,%u)", tag, p.r, p.g, p.b);
			}
		}
		if (dSrv) dSrv->Release();
		if (dDsv) dDsv->Release();
		if (cRtv) cRtv->Release();
		if (dTex) dTex->Release();
		if (cTex) cTex->Release();
	};

	// Simulate Arizona #58391 graphics-settings Reset transitions: 256x256 MSAA 4x -> Reset -> 192x192 1x -> Reset -> 256x256 MSAA 2x.
	runHbaoPass(256u, 256u, 4u, 2u, "256_MSAA4x_Hi");
	hbao.ReleaseRuntimeTargets();
	runHbaoPass(192u, 192u, 1u, 1u, "192_1x_Med");
	hbao.ReleaseRuntimeTargets();
	runHbaoPass(256u, 256u, 2u, 2u, "256_MSAA2x_Hi");
	hbao.Shutdown();

	// 4B: Contract checks on ResetState / ReleaseBackbuffer / ResetInternal.
	const std::string cmdStream = ReadText("src/gfx/d3d11_cmd_stream.cpp");
	const std::string cmdBuf    = ReadText("src/gfx/d3d11_cmd_buffer.cpp");
	const std::string presenter = ReadText("src/gfx/d3d11_presenter.cpp");
	const std::string devCore   = ReadText("src/gfx/d3d11_device_core.cpp");

	Check(cmdStream.find("ResetOnDeviceReset();") != std::string::npos,
	      "Suite 4B: CmdOp::ResetState must invoke ResetOnDeviceReset()");
	Check(cmdBuf.find("ReleaseSimColorSnapshots();") != std::string::npos &&
	      cmdBuf.find("ReleaseHudLayers();") != std::string::npos &&
	      cmdBuf.find("ReleaseSmallOffSnaps();") != std::string::npos &&
	      cmdBuf.find("m_hbao.ReleaseRuntimeTargets();") != std::string::npos,
	      "Suite 4B: ResetOnDeviceReset must release sim snapshots, HUD layers, smallOff snaps, and HBAO targets");
	Check(presenter.find("m_exec.ClearBoundTargets();") != std::string::npos,
	      "Suite 4B: D3D11Presenter::ReleaseBackbuffer must call m_exec.ClearBoundTargets()");
	const size_t resetPos = devCore.find("ProxyD3D11Device9::ResetInternal");
	const size_t endScenePos = devCore.find("ProxyD3D11Device9::EndScene(");
	const std::string resetBody = (resetPos != std::string::npos && endScenePos != std::string::npos && endScenePos > resetPos)
		? devCore.substr(resetPos, endScenePos - resetPos) : std::string{};
	Check(resetBody.find("ClearScratchDsvPool();") != std::string::npos,
	      "Suite 4B: ProxyD3D11Device9::ResetInternal must call ClearScratchDsvPool()");
}

} // namespace

int main()
{
	TestSuite1_VolumeOsdFseAndVsyncLock();
	TestSuite2_ChatHoverCursorHysteresis();

	ID3D11Device *dev = nullptr;
	ID3D11DeviceContext *ctx = nullptr;
	D3D_FEATURE_LEVEL fl = D3D_FEATURE_LEVEL_11_0;
	const HRESULT hr = D3D11CreateDevice(nullptr, D3D_DRIVER_TYPE_WARP, nullptr, 0u, nullptr, 0u,
	                                     D3D11_SDK_VERSION, &dev, &fl, &ctx);
	Check(SUCCEEDED(hr) && dev && ctx, "WARP D3D11 device creation must succeed (hr=0x%08X)", static_cast<unsigned>(hr));
	if (dev && ctx) {
		TestSuite3_MsaaStretchAndColourFilter(dev, ctx);
		TestSuite4_ResetStaleViewsAndHbao(dev, ctx);
		ctx->Release();
		dev->Release();
	}

	if (g_fails == 0) {
		printf("PASS: issue15_grey_flash_regression (all 4 suites GREEN)\n");
		return 0;
	}
	fprintf(stderr, "FAIL: %d check(s) failed\n", g_fails);
	return 1;
}
