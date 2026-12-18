// Copyright (c) 2026 Softik Inquisitor (https://t.me/softik_inquisitor). SPDX-License-Identifier: CC-BY-NC-SA-4.0 (see LICENSE).
#include "gfx/readback_staging.h"

#include <d3d11.h>
#include <cstdio>
#include <cstring>
#include <initializer_list>
#include <wrl/client.h>

#pragma comment(lib, "d3d11.lib")

using Microsoft::WRL::ComPtr;
using namespace mc::gfx;

static bool CheckMipCopies(ID3D11Device *dev, ID3D11DeviceContext *ctx, DXGI_FORMAT format, UINT blockBytes, UINT mips)
{
	constexpr UINT kMips = 4u;
	const D3D11_TEXTURE2D_DESC desc{ 8u, 8u, mips, 1u, format, { 1u, 0u }, D3D11_USAGE_DEFAULT, 0, 0, 0 };
	D3D11_SUBRESOURCE_DATA data[kMips]{};
	uint8_t pixels[kMips][256]{};
	for (UINT level = 0; level < mips; ++level) {
		const UINT side = 8u >> level;
		const UINT width = blockBytes ? (side + 3u) / 4u : side;
		const UINT pitch = width * (blockBytes ? blockBytes : 4u);
		memset(pixels[level], static_cast<int>(17u + level), sizeof(pixels[level]));
		data[level] = { pixels[level], pitch, 0u };
	}
	ComPtr<ID3D11Texture2D> texture;
	if (FAILED(dev->CreateTexture2D(&desc, data, &texture))) return false;
	const auto full = GetReadbackFootprint(format, 8u, 8u);
	const auto tiny = GetReadbackFootprint(format, 1u, 1u);
	if (tiny.width != (blockBytes ? 4u : 1u) || tiny.height != tiny.width || tiny.rows != 1u || tiny.Fits(full))
		return false;
	for (UINT start : { 0u, mips - 1u }) {
		const auto size = start == 0u ? full : tiny;
		const D3D11_TEXTURE2D_DESC stagingDesc{ size.width, size.height, 1u, 1u, format, { 1u, 0u },
		                                       D3D11_USAGE_STAGING, 0, D3D11_CPU_ACCESS_READ, 0 };
		ComPtr<ID3D11Texture2D> staging;
		if (FAILED(dev->CreateTexture2D(&stagingDesc, nullptr, &staging))) return false;
		for (UINT level = start; level < mips; ++level) {
			const UINT side = 8u >> level;
			const auto mip = GetReadbackFootprint(format, side, side);
			if (!size.Fits(mip)) return false;
			ctx->CopySubresourceRegion(staging.Get(), 0, 0, 0, 0, texture.Get(), level, nullptr);
			D3D11_MAPPED_SUBRESOURCE mapped{};
			if (FAILED(ctx->Map(staging.Get(), 0, D3D11_MAP_READ, 0, &mapped))) return false;
			bool same = true;
			for (UINT y = 0; y < mip.rows; ++y) {
				const auto *row = static_cast<const uint8_t *>(mapped.pData) + y * mapped.RowPitch;
				same &= memcmp(row, pixels[level] + y * data[level].SysMemPitch, data[level].SysMemPitch) == 0;
			}
			ctx->Unmap(staging.Get(), 0);
			if (!same) return false;
		}
	}
	return true;
}

static bool CheckOddMip(ID3D11Device *dev, ID3D11DeviceContext *ctx)
{
	constexpr auto fmt = DXGI_FORMAT_BC1_UNORM;
	const D3D11_TEXTURE2D_DESC desc{ 12u, 20u, 3u, 1u, fmt, { 1u, 0u }, D3D11_USAGE_DEFAULT, 0, 0, 0 };
	ComPtr<ID3D11Texture2D> texture;
	if (FAILED(dev->CreateTexture2D(&desc, nullptr, &texture))) return false;
	const uint8_t pixels[2][16] = {{ 1, 2, 3, 4, 5, 6, 7, 8 }, { 8, 7, 6, 5, 4, 3, 2, 1 }};
	ctx->UpdateSubresource(texture.Get(), 2, nullptr, pixels, 16, 0);
	ReadbackStaging staging;
	const auto mip = GetReadbackFootprint(fmt, 3u, 5u);
	if (!staging.Ensure(dev, fmt, GetReadbackFootprint(fmt, 12u, 20u)) ||
	    !staging.Ensure(dev, fmt, mip)) return false;
	ctx->CopySubresourceRegion(staging.Get(), 0, 0, 0, 0, texture.Get(), 2, nullptr);
	D3D11_MAPPED_SUBRESOURCE ms{};
	if (FAILED(ctx->Map(staging.Get(), 0, D3D11_MAP_READ, 0, &ms))) return false;
	const auto *data = static_cast<const uint8_t *>(ms.pData);
	const bool ok = ms.RowPitch >= 8 && !memcmp(data, pixels[0], 8) && !memcmp(data + ms.RowPitch, pixels[1], 8);
	ctx->Unmap(staging.Get(), 0);
	return ok;
}

static bool CheckStagingLifetime(ID3D11Device *dev)
{
	ReadbackStaging staging;
	const auto tiny = GetReadbackFootprint(DXGI_FORMAT_BC1_UNORM, 3u, 5u);
	if (tiny.width != 4u || tiny.height != 8u || tiny.rows != 2u) return false;
	if (!staging.Ensure(dev, DXGI_FORMAT_BC1_UNORM, { 16u, 16u, 4u })) return false;
	ComPtr<ID3D11Texture2D> first = staging.Get();
	if (!staging.Ensure(dev, DXGI_FORMAT_BC1_UNORM, tiny) || staging.Get() != first.Get()) return false;
	if (!staging.Ensure(dev, DXGI_FORMAT_BC3_UNORM, tiny) || staging.Get() == first.Get()) return false;
	D3D11_TEXTURE2D_DESC td{};
	staging.Get()->GetDesc(&td);
	if (td.Format != DXGI_FORMAT_BC3_UNORM || td.Width != 4 || td.Height != 8) return false;
	staging.Clear();
	if (staging.Get() != nullptr || !staging.Ensure(dev, DXGI_FORMAT_BC3_UNORM, tiny)) return false;
	staging.Get()->GetDesc(&td);
	return td.Width == 4 && td.Height == 8;
}

int main()
{
	ComPtr<ID3D11Device> dev;
	ComPtr<ID3D11DeviceContext> ctx;
	if (FAILED(D3D11CreateDevice(nullptr, D3D_DRIVER_TYPE_WARP, nullptr, 0, nullptr, 0,
	                             D3D11_SDK_VERSION, &dev, nullptr, &ctx))) return 1;
	if (!CheckStagingLifetime(dev.Get()) || !CheckOddMip(dev.Get(), ctx.Get())) return 1;
	struct Format { DXGI_FORMAT id; UINT blockBytes; };
	const Format formats[] = {
		{ DXGI_FORMAT_B8G8R8A8_UNORM, 0 }, { DXGI_FORMAT_R16G16_FLOAT, 0 },
		{ DXGI_FORMAT_BC1_UNORM, 8 }, { DXGI_FORMAT_BC2_UNORM, 16 }, { DXGI_FORMAT_BC3_UNORM, 16 },
		{ DXGI_FORMAT_BC4_UNORM, 8 }, { DXGI_FORMAT_BC5_UNORM, 16 },
	};
	for (const auto &format : formats) {
		if (CheckMipCopies(dev.Get(), ctx.Get(), format.id, format.blockBytes, 1u) &&
		    CheckMipCopies(dev.Get(), ctx.Get(), format.id, format.blockBytes, 4u)) continue;
		std::printf("Readback mip pixels mismatch, DXGI format %u\n", static_cast<unsigned>(format.id));
		return 1;
	}
	std::puts("texture_readback: mip staging reuse and BC block sizes PASS");
	return 0;
}
