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

#define CINTERFACE
#define D3D11_NO_HELPERS
#include <d3d11.h>
#include <d3d9.h>
#include <vector>
#include <unordered_map>
#include <cstdio>

#define private public
#include "gfx/retained_gpu.h"
#undef private

namespace {
using mc::gfx::GpuMotionDelta;
using mc::gfx::RetainedGpuRenderer;
ID3D11DeviceContext *realContext;
void *mapping;
unsigned mapCalls, unmapCalls, updates;
GpuMotionDelta motion[417]{};
bool fullUpload;

HRESULT STDMETHODCALLTYPE Map(ID3D11DeviceContext *, ID3D11Resource *, UINT, D3D11_MAP mode, UINT,
                              D3D11_MAPPED_SUBRESOURCE *out)
{
	if (mode != D3D11_MAP_WRITE_DISCARD) return E_FAIL;
	++mapCalls;
	*out = { mapping, sizeof(motion), sizeof(motion) };
	return S_OK;
}

void STDMETHODCALLTYPE Unmap(ID3D11DeviceContext *, ID3D11Resource *, UINT)
{
	++unmapCalls;
}

void STDMETHODCALLTYPE Update(ID3D11DeviceContext *, ID3D11Resource *buffer, UINT sub, const D3D11_BOX *box,
                              const void *data, UINT row, UINT depth)
{
	++updates;
	fullUpload = box && box->left == 0 && box->right == sizeof(motion) && data == motion;
	realContext->lpVtbl->UpdateSubresource(realContext, buffer, sub, box, data, row, depth);
}

HRESULT STDMETHODCALLTYPE RejectBuffer(ID3D11Device *, const D3D11_BUFFER_DESC *,
                                       const D3D11_SUBRESOURCE_DATA *, ID3D11Buffer **out)
{
	*out = nullptr;
	return E_OUTOFMEMORY;
}

bool TryUpload(RetainedGpuRenderer &renderer)
{
	__try {
		renderer.UploadMotionDeltas(motion, _countof(motion));
		return true;
	} __except (GetExceptionCode() == EXCEPTION_ACCESS_VIOLATION ? EXCEPTION_EXECUTE_HANDLER : EXCEPTION_CONTINUE_SEARCH) {
		return false;
	}
}
}

int main()
{
	ID3D11Device *dev = nullptr;
	if (FAILED(D3D11CreateDevice(nullptr, D3D_DRIVER_TYPE_WARP, nullptr, 0, nullptr, 0, D3D11_SDK_VERSION,
	                            &dev, nullptr, &realContext))) return 1;
	RetainedGpuRenderer renderer{};
	renderer.m_dev = dev;
	renderer.m_ctx = realContext;
	D3D11_BUFFER_DESC desc{};
	desc.ByteWidth = sizeof(motion);
	desc.Usage = D3D11_USAGE_DYNAMIC;
	desc.BindFlags = D3D11_BIND_SHADER_RESOURCE;
	desc.CPUAccessFlags = D3D11_CPU_ACCESS_WRITE;
	desc.MiscFlags = D3D11_RESOURCE_MISC_BUFFER_STRUCTURED;
	desc.StructureByteStride = sizeof(GpuMotionDelta);
	auto &buffer = renderer.m_motionBuf[renderer.m_ringIdx];
	auto &srv = renderer.m_motionSrv[renderer.m_ringIdx];
	D3D11_SHADER_RESOURCE_VIEW_DESC view{};
	view.ViewDimension = D3D11_SRV_DIMENSION_BUFFER;
	view.Buffer.NumElements = _countof(motion);
	if (FAILED(dev->lpVtbl->CreateBuffer(dev, &desc, nullptr, &buffer)) ||
	    FAILED(dev->lpVtbl->CreateShaderResourceView(dev, reinterpret_cast<ID3D11Resource *>(buffer), &view, &srv))) return 2;
	auto *original = renderer.MotionDeltaSrv();
	ID3D11DeviceContextVtbl vt{};
	vt.Map = Map;
	vt.Unmap = Unmap;
	vt.UpdateSubresource = Update;
	ID3D11DeviceContext ctx{ &vt };
	renderer.m_ctx = &ctx;
	mapping = VirtualAlloc(nullptr, 0x5000, MEM_RESERVE | MEM_COMMIT, PAGE_READWRITE);
	if (!mapping) return 3;
	DWORD prot{};
	if (!VirtualProtect(static_cast<uint8_t *>(mapping) + 0x4000, 0x1000, PAGE_NOACCESS, &prot)) return 4;
	motion[416].pivot[0] = 5.0f;
	if (!TryUpload(renderer)) {
		puts("FAIL: motion upload fault escaped");
		return 5;
	}
	if (mapCalls != 1 || unmapCalls != 1 || updates != 1 || !fullUpload || !renderer.MotionDeltaSrv() ||
	    renderer.MotionDeltaSrv() == original || !renderer.m_motionBindingChanged) return 6;
	if (!TryUpload(renderer) || mapCalls != 1 || unmapCalls != 1 || updates != 2) return 7;
	GpuMotionDelta last{};
	if (!renderer.GetMotionDelta(416, last) || last.pivot[0] != 5.0f) return 8;
	D3D11_BUFFER_DESC readDesc{};
	readDesc.ByteWidth = sizeof(motion);
	readDesc.Usage = D3D11_USAGE_STAGING;
	readDesc.CPUAccessFlags = D3D11_CPU_ACCESS_READ;
	ID3D11Buffer *readback = nullptr;
	if (FAILED(dev->lpVtbl->CreateBuffer(dev, &readDesc, nullptr, &readback))) return 9;
	auto *dst = reinterpret_cast<ID3D11Resource *>(readback);
	realContext->lpVtbl->CopyResource(realContext, dst, reinterpret_cast<ID3D11Resource *>(buffer));
	D3D11_MAPPED_SUBRESOURCE out{};
	if (FAILED(realContext->lpVtbl->Map(realContext, dst, 0, D3D11_MAP_READ, 0, &out))) return 10;
	const bool equal = out.pData && memcmp(out.pData, motion, sizeof(motion)) == 0;
	realContext->lpVtbl->Unmap(realContext, dst, 0);
	readback->lpVtbl->Release(readback);
	if (!equal) return 11;
	srv->lpVtbl->Release(srv);
	buffer->lpVtbl->Release(buffer);
	if (FAILED(dev->lpVtbl->CreateBuffer(dev, &desc, nullptr, &buffer)) ||
	    FAILED(dev->lpVtbl->CreateShaderResourceView(dev, reinterpret_cast<ID3D11Resource *>(buffer), &view, &srv))) return 12;
	renderer.m_motionUseDefault[renderer.m_ringIdx] = false;
	ID3D11DeviceVtbl rejectVtable{};
	rejectVtable.CreateBuffer = RejectBuffer;
	ID3D11Device rejectDevice{ &rejectVtable };
	renderer.m_dev = &rejectDevice;
	if (!TryUpload(renderer) || renderer.MotionDeltaSrv() || renderer.GetMotionDelta(416, last) ||
	    mapCalls != 2 || unmapCalls != 2 || updates != 2) return 13;
	renderer.m_dev = dev;
	if (!TryUpload(renderer) || !renderer.MotionDeltaSrv() || !renderer.GetMotionDelta(416, last) ||
	    mapCalls != 3 || unmapCalls != 3 || updates != 3) return 14;
	srv->lpVtbl->Release(srv);
	buffer->lpVtbl->Release(buffer);
	VirtualFree(mapping, 0u, MEM_RELEASE);
	realContext->lpVtbl->Release(realContext);
	dev->lpVtbl->Release(dev);
	puts("PASS: motion upload retires the bad mapping, rewrites the full range, and reuses the new slot");
	return 0;
}
