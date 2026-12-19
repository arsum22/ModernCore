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
#include <cstdio>
#include <memory>
#include <unordered_map>
#include <vector>
#include <wrl/client.h>

#define private public
#include "gfx/retained_gpu.h"
#undef private
#include "gfx/d3d11_cmd_stream.h"
#define IsSubtickEngineActive ReplayTestSubtickActive
#include "retained/local_live_pose.cpp"
#undef IsSubtickEngineActive

namespace mc::sim {
bool ReplayTestSubtickActive() { return true; }
}

namespace {

using Microsoft::WRL::ComPtr;
using mc::gfx::D3D11Executor;

template<class Tag, typename Tag::Pointer Member> struct Expose {
	friend typename Tag::Pointer Get(Tag) { return Member; }
};

using ReplayMethod = bool (D3D11Executor::*)(const mc::gfx::FrameCmdBuffer &, bool, bool, const D3DMATRIX *,
                                             ID3D11RenderTargetView *, ID3D11RenderTargetView *, float, float, float, bool &);
#define EXPOSE_PTR(member, pointer) struct member { using Pointer = pointer; friend Pointer Get(member); }; template struct Expose<member, &D3D11Executor::member>
#define EXPOSE(member, type) EXPOSE_PTR(member, type D3D11Executor::*)
EXPOSE(m_ctx, ID3D11DeviceContext *);
EXPOSE(m_retainedReady, bool);
EXPOSE(m_retained, mc::gfx::RetainedGpuRenderer);
EXPOSE(m_clRecordedWithLiveView, bool);
EXPOSE(m_clRecordedWithLivePose, bool);
EXPOSE(m_clHbaoQuality, uint32_t);
EXPOSE(m_replayCl, ID3D11CommandList *);
EXPOSE(m_replayClSeq, uint32_t);
EXPOSE(m_replayClFailedSeq, uint32_t);
EXPOSE(m_replayClRtv, ID3D11RenderTargetView *);
EXPOSE(m_replayClPoolEpoch, uint32_t);
EXPOSE_PTR(TryExecuteReplayCl, ReplayMethod);
#undef EXPOSE
#undef EXPOSE_PTR

bool SeedPose(bool fresh)
{
	using namespace mc::retained;
	LARGE_INTEGER frequency{}, now{};
	if (!QueryPerformanceFrequency(&frequency) || !QueryPerformanceCounter(&now)) return false;
	g_snap.boneCount = 1u;
	g_snap.publishQpc = now.QuadPart - (fresh ? 0LL : frequency.QuadPart);
	g_snap.currNode[0].quat[3] = 1.0f;
	g_snap.currNode[0].scale[0] = 1.0f;
	g_snap.currNode[0].scale[1] = 1.0f;
	g_snap.currNode[0].scale[2] = 1.0f;
	g_snap.invBind[0].right.x = 1.0f;
	g_snap.invBind[0].up.y = 1.0f;
	g_snap.invBind[0].at.z = 1.0f;
	g_active.store(true, std::memory_order_release);
	return true;
}

} // namespace

int main()
{
	using namespace mc::gfx;
	ComPtr<ID3D11Device> device;
	ComPtr<ID3D11DeviceContext> ctx, def;
	if (FAILED(D3D11CreateDevice(nullptr, D3D_DRIVER_TYPE_WARP, nullptr, 0u, nullptr, 0u, D3D11_SDK_VERSION,
	                            device.GetAddressOf(), nullptr, ctx.GetAddressOf())) ||
	    FAILED(device->CreateDeferredContext(0u, def.GetAddressOf()))) return 2;
	D3D11_TEXTURE2D_DESC desc{1u, 1u, 1u, 1u, DXGI_FORMAT_R8G8B8A8_UNORM, {1u, 0u}, D3D11_USAGE_DEFAULT,
	                         D3D11_BIND_RENDER_TARGET, 0u, 0u};
	ComPtr<ID3D11Texture2D> pixel, staging;
	ComPtr<ID3D11RenderTargetView> rtv;
	if (FAILED(device->CreateTexture2D(&desc, nullptr, pixel.GetAddressOf())) ||
	    FAILED(device->CreateRenderTargetView(pixel.Get(), nullptr, rtv.GetAddressOf()))) return 2;
	desc.Usage = D3D11_USAGE_STAGING;
	desc.BindFlags = 0u;
	desc.CPUAccessFlags = D3D11_CPU_ACCESS_READ;
	if (FAILED(device->CreateTexture2D(&desc, nullptr, staging.GetAddressOf()))) return 2;

	D3D11_BUFFER_DESC buffer{};
	buffer.ByteWidth = 256u;
	buffer.Usage = D3D11_USAGE_DYNAMIC;
	buffer.BindFlags = D3D11_BIND_SHADER_RESOURCE;
	buffer.CPUAccessFlags = D3D11_CPU_ACCESS_WRITE;
	ComPtr<ID3D11Buffer> bone, draw;
	if (FAILED(device->CreateBuffer(&buffer, nullptr, bone.GetAddressOf())) ||
	    FAILED(device->CreateBuffer(&buffer, nullptr, draw.GetAddressOf()))) return 2;

	auto exec = std::make_unique<D3D11Executor>();
	exec.get()->*Get(m_ctx{}) = ctx.Get();
	exec.get()->*Get(m_retainedReady{}) = true;
	auto &renderer = exec.get()->*Get(m_retained{});
	renderer.m_frameCacheValid = true;
	renderer.m_localPedBoneBuf = bone.Get();
	renderer.m_localPedDrawBuf = draw.Get();
	renderer.m_clLocalPedDrawCount = 1u;
	exec.get()->*Get(m_clRecordedWithLiveView{}) = true;
	exec.get()->*Get(m_clRecordedWithLivePose{}) = true;
	exec.get()->*Get(m_clHbaoQuality{}) = mc::g_cfg.ambientOcclusion;
	FrameCmdBuffer frames;
	frames.Reset(7u);
	const float red[4]{ 1.f, 0.f, 0.f, 1.f }, blue[4]{ 0.f, 0.f, 1.f, 1.f };
	def->ClearRenderTargetView(rtv.Get(), red);
	if (FAILED(def->FinishCommandList(FALSE, &(exec.get()->*Get(m_replayCl{}))))) return 2;
	exec.get()->*Get(m_replayClSeq{}) = frames.FrameSeq();
	exec.get()->*Get(m_replayClRtv{}) = rtv.Get();
	exec.get()->*Get(m_replayClPoolEpoch{}) = renderer.PoolEpoch();
	D3DMATRIX view{};
	bool directBb = false;
	const auto replay = Get(TryExecuteReplayCl{});
	if (!SeedPose(true) || !(exec.get()->*replay)(frames, true, false, &view, rtv.Get(), nullptr,
	                                          1.f, 1.f, 0.f, directBb)) return 2;

	ctx->ClearRenderTargetView(rtv.Get(), blue);
	if (!SeedPose(false)) return 2;
	const bool usedCached = (exec.get()->*replay)(frames, true, false, &view, rtv.Get(), nullptr,
	                                             1.f, 1.f, 0.f, directBb);
	ctx->CopyResource(staging.Get(), pixel.Get());
	D3D11_MAPPED_SUBRESOURCE mapped{};
	if (FAILED(ctx->Map(staging.Get(), 0u, D3D11_MAP_READ, 0u, &mapped))) return 2;
	const auto *rgba = static_cast<const uint8_t *>(mapped.pData);
	const bool untouched = rgba[0] == 0u && rgba[2] == 255u;
	ctx->Unmap(staging.Get(), 0u);
	exec->InvalidateReplayCl();
	if (usedCached || !untouched || (exec.get()->*Get(m_replayClFailedSeq{})) != frames.FrameSeq()) {
		std::puts("FAIL: replay executed with the expired local bone palette");
		return 1;
	}

	// A list using only the captured palette must still replay without a live ped.
	renderer.m_clLocalPedDrawCount = 0u;
	exec.get()->*Get(m_clRecordedWithLiveView{}) = true;
	frames.Reset(8u);
	def->ClearRenderTargetView(rtv.Get(), red);
	if (FAILED(def->FinishCommandList(FALSE, &(exec.get()->*Get(m_replayCl{}))))) return 2;
	exec.get()->*Get(m_replayClSeq{}) = frames.FrameSeq();
	exec.get()->*Get(m_replayClRtv{}) = rtv.Get();
	exec.get()->*Get(m_replayClPoolEpoch{}) = renderer.PoolEpoch();
	if (!(exec.get()->*replay)(frames, true, false, &view, rtv.Get(), nullptr, 1.f, 1.f, 0.f, directBb)) {
		std::puts("FAIL: replay using the captured palette was disabled");
		return 1;
	}
	exec->InvalidateReplayCl();
	std::puts("Replay rejects a command list with an expired local bone palette");
	return 0;
}
