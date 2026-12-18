// Copyright (c) 2026 Softik Inquisitor (https://t.me/softik_inquisitor). SPDX-License-Identifier: CC-BY-NC-SA-4.0 (see LICENSE).
#pragma once

#include <d3d11.h>
#include <stdint.h>

namespace mc::gfx {

struct ReadbackFootprint {
	uint32_t width;
	uint32_t height;
	uint32_t rows;

	bool Fits(const ReadbackFootprint &other) const
	{
		return width >= other.width && height >= other.height;
	}
};

inline ReadbackFootprint GetReadbackFootprint(DXGI_FORMAT format, uint32_t w, uint32_t h)
{
	const bool bc = (format >= DXGI_FORMAT_BC1_TYPELESS && format <= DXGI_FORMAT_BC5_SNORM) ||
	                (format >= DXGI_FORMAT_BC6H_TYPELESS && format <= DXGI_FORMAT_BC7_UNORM_SRGB);
	if (!bc) return { w, h, h };
	// BC mips below 4x4 still occupy one full block, and a standalone staging texture must be block aligned.
	return { (w + 3u) & ~3u, (h + 3u) & ~3u, (h + 3u) / 4u };
}

class ReadbackStaging {
public:
	ReadbackStaging() = default;
	~ReadbackStaging() { Clear(); }
	ReadbackStaging(const ReadbackStaging &) = delete;
	ReadbackStaging &operator=(const ReadbackStaging &) = delete;

	ID3D11Texture2D *Get() const { return m_texture; }

	void Clear()
	{
		if (m_texture) m_texture->Release();
		m_texture = nullptr;
	}

	bool Ensure(ID3D11Device *dev, DXGI_FORMAT format, const ReadbackFootprint &mip)
	{
		if (m_texture && m_format == format && m_capacity.Fits(mip)) return true;
		Clear();
		const D3D11_TEXTURE2D_DESC sd{ mip.width, mip.height, 1, 1, format, { 1, 0 }, D3D11_USAGE_STAGING,
		                                0, D3D11_CPU_ACCESS_READ, 0 };
		if (FAILED(dev->CreateTexture2D(&sd, nullptr, &m_texture)) || !m_texture) return false;
		m_capacity = mip;
		m_format = format;
		return true;
	}

private:
	ID3D11Texture2D *m_texture = nullptr; // [RenderThread]
	ReadbackFootprint m_capacity{}; // [RenderThread]
	DXGI_FORMAT m_format = DXGI_FORMAT_UNKNOWN; // [RenderThread]
};

} // namespace mc::gfx
