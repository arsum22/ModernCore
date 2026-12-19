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
#include "gfx/d3d11_device9.h"
#include <d3dcompiler.h>
#include <cstdio>
#include <cstring>
#include <utility>

namespace {
using namespace mc::gfx;
using Device = ProxyD3D11Device9;
struct Fixture {
	friend void Record(Fixture, Device *, FrameCmdBuffer *);
};
template<auto Current>
struct Access {
	friend void Record(Fixture, Device *device, FrameCmdBuffer *buffer) { device->*Current = buffer; }
};
template struct Access<&Device::m_curCmd>;
template<auto Failure>
struct Storage {
	friend void SetFailed(Fixture, FrameCmdBuffer &cmd) { cmd.*Failure = true; }
};
void SetFailed(Fixture, FrameCmdBuffer &);
template struct Storage<&FrameCmdBuffer::m_storageFailure>;

int failures;
void Check(bool ok, const char *msg)
{
	if (!ok) {
		printf("FAIL %s\n", msg);
		++failures;
	}
}

}

int main()
{
	using namespace mc::gfx;
	ID3D11Device *warp = nullptr;
	ID3D11DeviceContext *ctx = nullptr;
	if (FAILED(D3D11CreateDevice(nullptr, D3D_DRIVER_TYPE_WARP, nullptr, 0, nullptr, 0,
	                            D3D11_SDK_VERSION, &warp, nullptr, &ctx))) return 2;
	const auto create = [warp](UINT size, UINT levels, D3D11_USAGE usage, UINT cpu) {
		D3D11_TEXTURE2D_DESC d{size, size, levels, 1, DXGI_FORMAT_R8G8B8A8_UNORM, {1, 0}, usage, 0, cpu, 0};
		ID3D11Texture2D *tex = nullptr;
		warp->CreateTexture2D(&d, nullptr, &tex);
		return tex;
	};
	ID3D11Texture2D *source = create(8, 3, D3D11_USAGE_DEFAULT, 0);
	ID3D11Texture2D *dest = create(4, 2, D3D11_USAGE_DEFAULT, 0);
	ID3D11Texture2D *staging = create(4, 2, D3D11_USAGE_STAGING, D3D11_CPU_ACCESS_READ);
	if (!source || !dest || !staging) return 3;
	constexpr uint32_t colors[]{0xff040302u, 0xff987654u, 0xff332211u};
	for (UINT i = 0; i < 3; ++i) {
		const UINT size = 8u >> i;
		uint32_t pixels[64];
		for (auto &pixel : pixels) pixel = colors[i];
		ctx->UpdateSubresource(source, i, nullptr, pixels, size * 4, 0);
	}
	auto *dev = new Device(nullptr, nullptr, {}, 0, D3DDEVTYPE_HAL, 0);
	auto *cmd = new FrameCmdBuffer;
	cmd->Reset(1);
	Record(Fixture{}, dev, cmd);
	auto *src = new D11Texture9(nullptr, source, nullptr, 8, 8, 3, 0, D3DFMT_A8B8G8R8, D3DPOOL_SYSTEMMEM, false);
	auto *dst = new D11Texture9(nullptr, dest, nullptr, 4, 4, 2, 0, D3DFMT_A8B8G8R8, D3DPOOL_DEFAULT, false);
	auto *missing = new D11Texture9(nullptr, nullptr, nullptr, 4, 4, 2, 0, D3DFMT_A8B8G8R8, D3DPOOL_DEFAULT, false);
	Check(FAILED(dev->UpdateTexture(src, missing)), "unrecordable copy reported success");
	Check(FAILED(dev->UpdateTexture(dst, src)), "reversed mip chains accepted");
	cmd->Reset(2);
	SetFailed(Fixture{}, *cmd);
	Check(FAILED(dev->UpdateTexture(src, dst)), "failed command buffer reported success");
	cmd->Reset(3);
	Check(SUCCEEDED(dev->UpdateTexture(src, dst)), "matching mip chain failed");
	auto *exec = new D3D11Executor;
	if (!exec->Init(warp, ctx)) return 4;
	exec->Execute(*cmd, false, nullptr, nullptr);
	ctx->CopyResource(staging, dest);
	for (UINT i = 0; i < 2; ++i) {
		D3D11_MAPPED_SUBRESOURCE read{};
		if (FAILED(ctx->Map(staging, i, D3D11_MAP_READ, 0, &read))) return 5;
		Check(*static_cast<const uint32_t *>(read.pData) == colors[i + 1], "copy used incorrect source mip");
		ctx->Unmap(staging, i);
	}
	exec->Shutdown();
	delete exec;
	Record(Fixture{}, dev, nullptr);
	delete cmd;
	src->Release();
	dst->Release();
	missing->Release();
	Check(dev->Release() == 0, "device reference leak");
	staging->Release();
	dest->Release();
	source->Release();
	ctx->Release();
	warp->Release();
	printf("texture_mip_copy failures=%d\n", failures);
	return failures != 0;
}
