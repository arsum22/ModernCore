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

#define CINTERFACE
#define D3D11_NO_HELPERS
#include <d3d11.h>
#include <d3d9.h>
#include <cstdio>
#include <unordered_map>
#include <vector>

#define private public
#include "gfx/retained_gpu.h"
#undef private

namespace {

using mc::gfx::RetainedGpuRenderer;
constexpr UINT kBytes = 0x27D8u;
constexpr UINT kOffset = 0x880u;
constexpr UINT kDst = 48u;
constexpr UINT kStage = RetainedGpuRenderer::kMegaStageBytes;

// Report #187576 hit the first byte of an unavailable page with 88 bytes still to write.
static_assert(kOffset + kBytes - 0x3000u == 88u);
uint32_t indices[kBytes / sizeof(uint32_t)];
uint8_t *mapped;
ID3D11Buffer stage{}, dst{};
ID3D11DeviceContextVtbl methods{};
ID3D11DeviceContext context{ &methods };
RetainedGpuRenderer renderer;
D3D11_MAP mode{};
unsigned maps, unmaps, copies, updates;
UINT expectedStart;
bool checked;

HRESULT STDMETHODCALLTYPE Map(ID3D11DeviceContext *, ID3D11Resource *, UINT, D3D11_MAP mt, UINT,
                              D3D11_MAPPED_SUBRESOURCE *out)
{
	++maps;
	mode = mt;
	*out = { mapped, kStage, kStage };
	return S_OK;
}

void STDMETHODCALLTYPE Unmap(ID3D11DeviceContext *, ID3D11Resource *, UINT)
{
	++unmaps;
}

void STDMETHODCALLTYPE Update(ID3D11DeviceContext *, ID3D11Resource *dest, UINT, const D3D11_BOX *box,
                              const void *src, UINT, UINT)
{
	++updates;
	checked = dest == reinterpret_cast<ID3D11Resource *>(&dst) && box && box->left == kDst &&
	          box->right == kDst + kBytes && src == indices && maps == unmaps;
}

void STDMETHODCALLTYPE Copy(ID3D11DeviceContext *, ID3D11Resource *dest, UINT, UINT x, UINT, UINT,
                            ID3D11Resource *src, UINT, const D3D11_BOX *box)
{
	++copies;
	checked = maps == unmaps && dest == reinterpret_cast<ID3D11Resource *>(&dst) && x == kDst &&
	          src == reinterpret_cast<ID3D11Resource *>(&stage) && box && box->left == expectedStart &&
	          box->right == expectedStart + kBytes && memcmp(mapped + expectedStart, indices, kBytes) == 0;
}

bool Upload()
{
	checked = false;
	__try {
		renderer.UploadMeshIndices(kDst / sizeof(uint32_t), indices, _countof(indices));
		return checked;
	} __except (GetExceptionCode() == EXCEPTION_ACCESS_VIOLATION ? EXCEPTION_EXECUTE_HANDLER : EXCEPTION_CONTINUE_SEARCH) {
		std::puts("FAIL: access violation escaped retained upload");
		return false;
	}
}

} // namespace

int main()
{
	methods.Map = Map;
	methods.Unmap = Unmap;
	methods.UpdateSubresource = Update;
	methods.CopySubresourceRegion = Copy;
	renderer.SetContext(&context);
	renderer.m_megaIb = &dst;
	renderer.m_megaStageBuf = &stage;
	renderer.m_megaStageOff = kOffset;
	renderer.m_megaStageNeedDiscard = false;
	for (uint32_t i = 0; i < _countof(indices); ++i) indices[i] = i + 1;

	mapped = static_cast<uint8_t *>(VirtualAlloc(nullptr, kStage, MEM_RESERVE, PAGE_NOACCESS));
	if (!mapped || !VirtualAlloc(mapped, 0x3000, MEM_COMMIT, PAGE_READWRITE)) return 2;
	if (!Upload() || mode != D3D11_MAP_WRITE_NO_OVERWRITE || maps != 1 || unmaps != 1 || copies || updates != 1)
		return 3;
	if (!Upload() || mode != D3D11_MAP_WRITE_DISCARD || maps != 2 || unmaps != 2 || copies != 1 || updates != 1)
		return 4;
	if (renderer.m_megaStageOff != kBytes || renderer.m_megaStageNeedDiscard) return 5;
	if (!VirtualAlloc(mapped, kStage, MEM_COMMIT, PAGE_READWRITE)) return 2;
	expectedStart = (kBytes + 15u) & ~15u;
	if (!Upload() || mode != D3D11_MAP_WRITE_NO_OVERWRITE || maps != 3 || unmaps != 3 || copies != 2 ||
	    updates != 1 || renderer.m_megaStageOff != expectedStart + kBytes) return 6;
	renderer.m_megaStageOff = kStage - 16u;
	expectedStart = 0u;
	if (!Upload() || mode != D3D11_MAP_WRITE_DISCARD || maps != 4 || unmaps != 4 || copies != 3 || updates != 1)
		return 7;
	VirtualFree(mapped, 0, MEM_RELEASE);
	mapped = nullptr;
	if (!Upload() || maps != 5 || unmaps != 5 || copies != 3 || updates != 2) return 8;
	std::puts("PASS retained upload: inaccessible page, full retry, append, wrap and null mapping");
	return 0;
}
