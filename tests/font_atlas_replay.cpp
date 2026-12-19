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
#include <wrl/client.h>
#include "gfx/d3d11_device9.h"
using namespace mc::gfx;

// Inspect private CPU state using an explicit instantiation, without changing production headers.
template<class Tag, auto member> struct Access {
	Access() { Tag::value=member; }
	static Access inst;
};
template<class Tag, auto member> Access<Tag,member> Access<Tag,member>::inst{};
struct Cur { inline static FrameCmdBuffer *ProxyD3D11Device9::*value{}; };
#pragma comment(lib, "winhttp.lib")
struct Presenter { inline static D3D11Presenter ProxyD3D11Device9::*value{}; };
struct Device { inline static ID3D11Device *D3D11Presenter::*value{}; };
template struct Access<Cur, &ProxyD3D11Device9::m_curCmd>;
template struct Access<Presenter, &ProxyD3D11Device9::m_presenter>;
template struct Access<Device, &D3D11Presenter::m_dev>;
using Microsoft::WRL::ComPtr;

static bool CheckGlyphs(ID3D11DeviceContext *ctx, ID3D11Texture2D *stage, ID3D11Texture2D *atlas, int pass)
{
	ctx->CopyResource(stage, atlas);
	D3D11_MAPPED_SUBRESOURCE map{};
	if (FAILED(ctx->Map(stage, 0, D3D11_MAP_READ, 0, &map))) return false;
	const auto *row = reinterpret_cast<const DWORD *>(static_cast<const BYTE *>(map.pData) + 6 * map.RowPitch);
	const bool ok = row[1] == 0xFF102030 && row[13] == 0xFFFFFFFF && row[24] == 0xFF405060 && row[29] == 0;
	std::printf("pass=%d initial=%08lX added=%08lX subsequent=%08lX blank=%08lX %s\n",
	            pass, row[1], row[13], row[24], row[29], ok ? "PASS" : "FAIL");
	ctx->Unmap(stage, 0);
	return ok;
}

static bool Glyph(IDirect3DTexture9 *atlas, LONG x, DWORD color)
{
	const RECT box{x, 4, x + 4, 8};
	D3DLOCKED_RECT lock{};
	if (FAILED(atlas->LockRect(0, &lock, &box, 0)) || !lock.pBits) return false;
	for (int y = 0; y < 4; ++y) {
		auto *row = reinterpret_cast<DWORD *>(static_cast<BYTE *>(lock.pBits) + y * lock.Pitch);
		for (int i = 0; i < 4; ++i) row[i] = color;
	}
	return SUCCEEDED(atlas->UnlockRect(0));
}

int main()
{
	ComPtr<ID3D11Device> gpu;
	ComPtr<ID3D11DeviceContext> ctx;
	if (FAILED(D3D11CreateDevice(nullptr, D3D_DRIVER_TYPE_WARP, nullptr, 0, nullptr, 0, D3D11_SDK_VERSION, &gpu, nullptr, &ctx))) return 2;
	auto *dev = new ProxyD3D11Device9(nullptr, nullptr, {}, 0, D3DDEVTYPE_HAL, D3DCREATE_MULTITHREADED);
	auto *cmd = new FrameCmdBuffer;
	cmd->Reset(127);
	dev->*Cur::value = cmd;
	(dev->*Presenter::value).*Device::value = gpu.Get();
	auto *exec = new D3D11Executor;
	if (!exec->Init(gpu.Get(), ctx.Get())) return 2;

	D3D11_TEXTURE2D_DESC d{};
	d.Width = d.Height = 128;
	d.MipLevels = d.ArraySize = d.SampleDesc.Count = 1;
	d.Format = DXGI_FORMAT_B8G8R8A8_UNORM;
	d.BindFlags = D3D11_BIND_RENDER_TARGET;
	ComPtr<ID3D11Texture2D> main, off;
	ComPtr<ID3D11RenderTargetView> mainView, offView;
	if (FAILED(gpu->CreateTexture2D(&d, nullptr, &main)) || FAILED(gpu->CreateTexture2D(&d, nullptr, &off)) ||
	    FAILED(gpu->CreateRenderTargetView(main.Get(), nullptr, &mainView)) ||
	    FAILED(gpu->CreateRenderTargetView(off.Get(), nullptr, &offView))) return 2;
	// Amazing alternates main and full-size offscreen targets, requiring live replay of post-processing.
	for (int i = 0; i < 2; ++i) {
		cmd->Emit(CmdOp::SetTargets, CmdSetTargets{offView.Get(), nullptr, nullptr, nullptr, 128, 128});
		cmd->Emit(CmdOp::SetTargets, CmdSetTargets{mainView.Get(), nullptr, nullptr, nullptr, 128, 128});
	}
	// A regular scene copy must continue reading the current frame on each replay.
	ComPtr<ID3D11Texture2D> scene;
	ComPtr<ID3D11RenderTargetView> sceneView;
	if (FAILED(gpu->CreateTexture2D(&d, nullptr, &scene)) ||
	    FAILED(gpu->CreateRenderTargetView(scene.Get(), nullptr, &sceneView))) return 2;
	CmdStretchRect live{};
	live.srcTex = scene.Get();
	live.dstTex = off.Get();
	live.srcW = live.dstW = live.srcH = live.dstH = 128;
	cmd->Emit(CmdOp::StretchRect, live);
	D3D11_TEXTURE2D_DESC read = d;
	read.BindFlags = 0;
	read.Usage = D3D11_USAGE_STAGING;
	read.CPUAccessFlags = D3D11_CPU_ACCESS_READ;
	ComPtr<ID3D11Texture2D> color;
	if (FAILED(gpu->CreateTexture2D(&read, nullptr, &color))) return 2;
	ComPtr<IDirect3DTexture9> font;
	if (FAILED(dev->CreateTexture(1024, 1024, 1, 0, D3DFMT_A8R8G8B8, D3DPOOL_MANAGED, &font, nullptr))) return 2;
	auto *atlas = static_cast<D11Texture9 *>(font.Get());
	D3DLOCKED_RECT lock{};
	if (FAILED(font->LockRect(0, &lock, nullptr, 0)) || !lock.pBits) return 2;
	memset(lock.pBits, 0, 1024u * lock.Pitch);
	if (FAILED(font->UnlockRect(0)) || !Glyph(atlas, 1, 0xFF102030)) return 2;
	auto *old = atlas->D3DTex();
	if (FAILED(dev->SetTexture(0, font.Get())) || !Glyph(atlas, 12, 0xFFFFFFFF) ||
	    !Glyph(atlas, 23, 0xFF405060) || old == atlas->D3DTex()) return 3;
	atlas->D3DTex()->GetDesc(&d);
	d.Usage = D3D11_USAGE_STAGING;
	d.CPUAccessFlags = D3D11_CPU_ACCESS_READ;
	d.BindFlags = d.MiscFlags = 0;
	ComPtr<ID3D11Texture2D> stage;
	if (FAILED(gpu->CreateTexture2D(&d, nullptr, &stage))) return 2;
	bool ok = true;
	for (int pass = 0; pass < 4; ++pass) {
		const float value = float(pass & 1);
		const float rgba[4] = {value, value, value, 1.0f};
		ctx->ClearRenderTargetView(sceneView.Get(), rgba);
		exec->Execute(*cmd, pass != 0, nullptr, mainView.Get());
		ctx->CopyResource(color.Get(), off.Get());
		D3D11_MAPPED_SUBRESOURCE map{};
		if (FAILED(ctx->Map(color.Get(), 0, D3D11_MAP_READ, 0, &map))) return 2;
		if (*static_cast<const DWORD *>(map.pData) != ((pass & 1) ? 0xFFFFFFFF : 0xFF000000)) {
			std::printf("FAIL live scene copy at pass %d\n", pass);
			ok = false;
		}
		ctx->Unmap(color.Get(), 0);
		ok &= CheckGlyphs(ctx.Get(), stage.Get(), atlas->D3DTex(), pass);
	}
	exec->Shutdown();
	delete exec;
	dev->SetTexture(0, nullptr);
	cmd->ReleaseRetained();
	dev->*Cur::value = nullptr;
	delete cmd;
	font.Reset();
	(dev->*Presenter::value).*Device::value = nullptr;
	dev->Release();
	return ok ? 0 : 1;
}
