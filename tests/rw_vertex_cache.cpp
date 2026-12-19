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
#include <cstdio>

#define InvalidateRwVertexCache InvalidateTestRwVertexCache
#include "../src/gfx/d3d11_device_state.cpp"
#undef InvalidateRwVertexCache

namespace {
using namespace mc::gfx;
using Device = ProxyD3D11Device9;
constexpr uint32_t kInvalid = 0xFFFFFFFFu;
uint32_t cachedFvf, cachedDecl;

struct Fixture {
	friend void Record(Fixture, Device *, FrameCmdBuffer *);
};
template<auto Current>
struct Access {
	friend void Record(Fixture, Device *device, FrameCmdBuffer *buffer) { device->*Current = buffer; }
};
template struct Access<&Device::m_curCmd>;
}

void mc::InvalidateTestRwVertexCache(bool includeFvf, uintptr_t boundDecl, uint32_t boundFvf)
{
	UpdateRwVertexCacheValues(cachedDecl, cachedFvf, includeFvf, boundDecl, boundFvf);
}

int main()
{
	constexpr DWORD kHudFvf = D3DFVF_XYZRHW | D3DFVF_DIFFUSE;
	const D3DVERTEXELEMENT9 positionOnly[] = {
		{ 0, 0, D3DDECLTYPE_FLOAT4, D3DDECLMETHOD_DEFAULT, D3DDECLUSAGE_POSITIONT, 0 },
		D3DDECL_END()
	};

	auto *device = new Device(nullptr, nullptr, {}, 0, D3DDEVTYPE_HAL, 0);
	auto *cmd = new FrameCmdBuffer;
	cmd->Reset(1);
	Record(Fixture{}, device, cmd);
	IDirect3DVertexDeclaration9 *modDecl = nullptr, *hudDecl = nullptr;
	if (FAILED(device->CreateVertexDeclaration(positionOnly, &modDecl)) ||
	    FAILED(device->SetFVF(kHudFvf)) ||
	    FAILED(device->GetVertexDeclaration(&hudDecl)) || !hudDecl) {
		puts("FAIL could not set up vertex declarations");
		return 1;
	}
	const uint32_t hudDeclId = reinterpret_cast<uintptr_t>(hudDecl);
	auto restoreRenderWareCache = [&]() { cachedFvf = kHudFvf; cachedDecl = hudDeclId; };
	auto cacheInvalidated = [&]() { return cachedFvf == kInvalid && cachedDecl == kInvalid; };

	restoreRenderWareCache();
	const bool direct = SUCCEEDED(device->SetVertexDeclaration(modDecl)) && cacheInvalidated();

	device->SetVertexDeclaration(hudDecl);
	restoreRenderWareCache();
	IDirect3DStateBlock9 *block = nullptr;
	if (FAILED(device->BeginStateBlock()) ||
	    FAILED(device->SetVertexDeclaration(modDecl)) ||
	    FAILED(device->EndStateBlock(&block)) || !block) {
		puts("FAIL could not record the declaration state block");
		return 1;
	}
	const bool recordingPreservedCache = cachedFvf == kHudFvf && cachedDecl == hudDeclId;
	const bool applied = SUCCEEDED(block->Apply()) && cacheInvalidated();
	restoreRenderWareCache();
	const bool cleared = SUCCEEDED(device->SetVertexDeclaration(nullptr)) && cacheInvalidated();
	restoreRenderWareCache();
	cachedFvf = kInvalid;
	const bool native = SUCCEEDED(device->SetVertexDeclaration(hudDecl)) &&
	                    cachedDecl == hudDeclId && cachedFvf == kInvalid;
	restoreRenderWareCache();
	const DWORD externalFvf = D3DFVF_XYZ | D3DFVF_DIFFUSE;
	const bool external = SUCCEEDED(device->SetFVF(externalFvf)) && cacheInvalidated();

	// RenderWare publishes its FVF before calling the device.
	cachedDecl = kInvalid;
	cachedFvf = kHudFvf;
	const bool nativeFvf = SUCCEEDED(device->SetFVF(kHudFvf)) &&
	                       cachedFvf == kHudFvf && cachedDecl == kInvalid;
	block->Release();
	hudDecl->Release();
	modDecl->Release();
	Record(Fixture{}, device, nullptr);
	delete cmd;
	device->Release();

	auto *recording = new Device(nullptr, nullptr, {}, 0, D3DDEVTYPE_HAL, 0);
	const bool recordingReleased = SUCCEEDED(recording->BeginStateBlock()) && recording->Release() == 0;
	if (!recordingReleased) recording->EndStateBlock(nullptr);

	auto *bound = new Device(nullptr, nullptr, {}, 0, D3DDEVTYPE_HAL, 0);
	cmd = new FrameCmdBuffer;
	cmd->Reset(1);
	Record(Fixture{}, bound, cmd);
	IDirect3DVertexDeclaration9 *decl = nullptr;
	if (FAILED(bound->CreateVertexDeclaration(positionOnly, &decl)) ||
	    FAILED(bound->SetVertexDeclaration(decl))) return 1;
	decl->Release();
	IDirect3DDevice9 *owner = nullptr;
	const bool resurrected = SUCCEEDED(bound->GetVertexDeclaration(&decl)) && decl &&
	                         SUCCEEDED(decl->GetDevice(&owner)) && owner == bound;
	if (owner) owner->Release();
	if (decl) decl->Release();
	cmd->Reset(2);
	const bool declarationReleased = bound->Release() == 0;
	if (!declarationReleased) {
		bound->AddRef();
		bound->SetVertexDeclaration(nullptr);
		Record(Fixture{}, bound, nullptr);
		bound->Release();
	}
	delete cmd;

	auto *published = new Device(nullptr, nullptr, {}, 0, D3DDEVTYPE_HAL, 0);
	IDirect3DStateBlock9 *exported = nullptr;
	if (FAILED(published->BeginStateBlock()) || FAILED(published->EndStateBlock(&exported)) || !exported) return 1;
	const bool exportedKeepsDevice = published->Release() == 1;
	exported->Release();

	if (!recordingReleased || !resurrected || !declarationReleased || !exportedKeepsDevice) {
		printf("FAIL device lifetime: recording=%d reacquired=%d declaration=%d exported=%d\n",
		       recordingReleased, resurrected, declarationReleased, exportedKeepsDevice);
		return 1;
	}

	if (!external) {
		puts("FAIL external SetFVF kept RenderWare's last FVF");
		return 1;
	}
	if (!nativeFvf) {
		puts("FAIL native SetFVF cleared RenderWare's current FVF");
		return 1;
	}
	if (!direct || !recordingPreservedCache || !applied || !cleared || !native) {
		printf("FAIL vertex cache: direct=%d recording=%d apply=%d clear=%d native=%d\n",
		       direct, recordingPreservedCache, applied, cleared, native);
		return 1;
	}
	puts("rw_vertex_cache: PASS");
	return 0;
}
