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
#include "gfx/d3d11_cmd_stream.h"
#include <cstdio>
#include <vector>
#include <wrl/client.h>

namespace {
using namespace mc::gfx;
using Microsoft::WRL::ComPtr;
using Exec = D3D11Executor;
struct Fixture {
	friend bool TestPressure(Fixture, Exec &, ID3D11Device *, ID3D11DeviceContext *, ID3D11Texture2D *);
};

template<auto Dev, auto Context, auto Upload, auto Retained, auto Slots, auto Clear>
struct Access {
	friend bool TestPressure(Fixture, Exec &exec, ID3D11Device *dev, ID3D11DeviceContext *ctx, ID3D11Texture2D *tex)
	{
		exec.*Dev = dev;
		exec.*Context = ctx;
		auto bytes = [&]() {
			uint64_t total = 0;
			for (auto *slot : exec.*Slots) {
				if (!slot) continue;
				D3D11_TEXTURE2D_DESC desc{};
				slot->GetDesc(&desc);
				total += uint64_t(desc.Width) * desc.Height * 4;
			}
			return total;
		};
		static FrameCmdBuffer frame;
		auto trim = [&](bool replay) {
			(exec.*Retained)(CmdOp::RetainedTrimPools, nullptr, frame, replay, false, false, nullptr, 0u);
		};
		// The market log includes a 2048x4096 BGRA allocation before a burst of small textures.
		std::vector<uint8_t> pixels(2048u * 4096u * 4u, 0x77);
		CmdUploadTex2D cmd{tex, 0, 0, 0, 2048, 4096, 0, 8192, 6};
		(exec.*Upload)(cmd, pixels.data());
		const auto initial = bytes();
		trim(true);
		const auto replay = bytes();
		trim(false);
		const auto trimmed = bytes();
		cmd = {tex, 0, 0, 0, 256, 256, 0, 1024, 4};
		pixels[0] = 0x44;
		(exec.*Upload)(cmd, pixels.data());
		const auto nextBytes = bytes();
		(exec.*Clear)();
		exec.*Dev = nullptr;
		exec.*Context = nullptr;
		printf("staging bytes: initial=%llu replay=%llu pressure=%llu next=%llu\n", initial, replay, trimmed, nextBytes);
		return initial == pixels.size() && replay == initial && trimmed == 0 && nextBytes == 256u * 256u * 4u;
	}
};
template struct Access<&Exec::m_dev, &Exec::m_ctx, &Exec::UploadTex2DZeroStall, &Exec::ExecuteRetainedOp,
                       &Exec::m_texUpStg, &Exec::ReleaseTexUploadStaging>;
}

int main()
{
	ComPtr<ID3D11Device> dev;
	ComPtr<ID3D11DeviceContext> ctx;
	if (FAILED(D3D11CreateDevice(nullptr, D3D_DRIVER_TYPE_WARP, nullptr, 0, nullptr, 0, D3D11_SDK_VERSION,
	                             &dev, nullptr, &ctx))) return 2;
	D3D11_TEXTURE2D_DESC desc{2048, 4096, 1, 1, DXGI_FORMAT_B8G8R8A8_UNORM, {1, 0}, D3D11_USAGE_DEFAULT,
	                          D3D11_BIND_SHADER_RESOURCE, 0, 0};
	ComPtr<ID3D11Texture2D> tex, read;
	if (FAILED(dev->CreateTexture2D(&desc, nullptr, &tex))) return 3;
	static Exec exec;
	const bool trimmed = TestPressure(Fixture{}, exec, dev.Get(), ctx.Get(), tex.Get());
	desc.Width = 257;
	desc.Height = 1;
	desc.Usage = D3D11_USAGE_STAGING;
	desc.BindFlags = 0;
	desc.CPUAccessFlags = D3D11_CPU_ACCESS_READ;
	if (FAILED(dev->CreateTexture2D(&desc, nullptr, &read))) return 4;
	const D3D11_BOX box{0, 0, 0, 257, 1, 1};
	ctx->CopySubresourceRegion(read.Get(), 0, 0, 0, 0, tex.Get(), 0, &box);
	D3D11_MAPPED_SUBRESOURCE result{};
	if (FAILED(ctx->Map(read.Get(), 0, D3D11_MAP_READ, 0, &result))) return 5;
	auto *data = static_cast<const uint8_t *>(result.pData);
	const bool intact = data[0] == 0x44 && data[1024] == 0x77;
	ctx->Unmap(read.Get(), 0);
	if (!intact) return 6;
	return trimmed ? 0 : 1;
}
