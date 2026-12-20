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
#include "gfx/mapped_upload.h"
#include <cstdio>

namespace {
using namespace mc::gfx;

template<class Tag, auto member> struct Access {
	Access() { Tag::value = member; }
	static Access inst;
};
template<class Tag, auto member> Access<Tag, member> Access<Tag, member>::inst{};
struct Device { inline static ID3D11Device *D3D11Executor::*value{}; };
struct Context { inline static ID3D11DeviceContext *D3D11Executor::*value{}; };
struct Upload { inline static void (D3D11Executor::*value)(const CmdUploadTex2D &, const uint8_t *){}; };
struct Clear { inline static void (D3D11Executor::*value)(){}; };
template struct Access<Device, &D3D11Executor::m_dev>;
template struct Access<Context, &D3D11Executor::m_ctx>;
template struct Access<Upload, &D3D11Executor::UploadTex2DZeroStall>;
template struct Access<Clear, &D3D11Executor::ReleaseTexUploadStaging>;

// A 256-pixel patch in an existing 2048-wide slot hits the page from #187854 on row 142.
constexpr UINT kPitch = 8192, kHeight = 288, kBytes = kPitch * kHeight;
constexpr UINT kFaultOffset = 0x11C000;
static_assert(kFaultOffset == 142 * kPitch);
uint8_t pixels[kBytes];
uint8_t *mapped;
UINT pitch = kPitch;
D3D11Executor exec;
CmdUploadTex2D cmd;
unsigned maps, unmaps, copies, updates;
bool correct = true;

HRESULT STDMETHODCALLTYPE Map(ID3D11DeviceContext *, ID3D11Resource *, UINT, D3D11_MAP mode, UINT flags,
                              D3D11_MAPPED_SUBRESOURCE *out)
{
	correct &= maps == unmaps && mode == D3D11_MAP_WRITE;
	++maps;
	const bool reuse = maps == 2 || maps == 4;
	correct &= flags == (reuse ? D3D11_MAP_FLAG_DO_NOT_WAIT : 0u);
	*out = {mapped, pitch, kBytes};
	return S_OK;
}

void STDMETHODCALLTYPE Unmap(ID3D11DeviceContext *, ID3D11Resource *, UINT)
{
	++unmaps;
}

void STDMETHODCALLTYPE Copy(ID3D11DeviceContext *, ID3D11Resource *dst, UINT sub, UINT x, UINT y, UINT,
                            ID3D11Resource *, UINT, const D3D11_BOX *box)
{
	++copies;
	correct &= maps == unmaps && dst == cmd.tex && sub == cmd.subres && x == cmd.x && y == cmd.y &&
	           box && !box->left && !box->top && box->right == cmd.w && box->bottom == cmd.h;
	for (UINT row = 0; row < cmd.h; ++row)
		correct &= !memcmp(mapped + pitch * row, pixels + cmd.rowPitch * row, cmd.w * 4u);
}

void STDMETHODCALLTYPE Update(ID3D11DeviceContext *, ID3D11Resource *dst, UINT sub, const D3D11_BOX *box,
                              const void *src, UINT srcPitch, UINT)
{
	++updates;
	correct &= maps == unmaps && dst == cmd.tex && sub == cmd.subres && src == pixels && srcPitch == cmd.rowPitch;
	if (cmd.isBlockCompressed & 2u) correct &= !box;
	else correct &= box && box->left == cmd.x && box->top == cmd.y &&
	                box->right == cmd.x + cmd.w && box->bottom == cmd.y + cmd.h;
}

// Only the context is simulated. WARP owns the textures, including allocation and retirement of ring slots.
struct ContextMethods {
	void *beforeMap[14];
	decltype(&Map) map;
	decltype(&Unmap) unmap;
	void *beforeCopy[30];
	decltype(&Copy) copy;
	void *copyResource;
	decltype(&Update) update;
} methods{ {}, Map, Unmap, {}, Copy, nullptr, Update };
ContextMethods *table = &methods;

bool CheckFaultScope()
{
	EXCEPTION_RECORD record{};
	EXCEPTION_POINTERS ep{ &record, nullptr };
	record.ExceptionCode = EXCEPTION_ACCESS_VIOLATION;
	record.NumberParameters = 2;
	record.ExceptionInformation[0] = 1;
	auto filter = [&](UINT offset) {
		record.ExceptionInformation[1] = reinterpret_cast<uintptr_t>(mapped) + offset;
		return FilterMappedWriteFault(&ep, mapped, 8, 2, 16);
	};
	if (filter(8) != EXCEPTION_CONTINUE_SEARCH || filter(23) != EXCEPTION_EXECUTE_HANDLER ||
	    filter(24) != EXCEPTION_CONTINUE_SEARCH || filter(32) != EXCEPTION_CONTINUE_SEARCH) return false;
	record.ExceptionInformation[0] = 0;
	if (filter(16) != EXCEPTION_CONTINUE_SEARCH) return false;
	if (TryWriteMappedUpload(reinterpret_cast<void *>(UINTPTR_MAX - 3u), pixels, 8)) return false;
	__try {
		TryWriteMappedUpload(pixels, mapped + kFaultOffset, 1024);
		return false;
	} __except (GetExceptionCode() == EXCEPTION_ACCESS_VIOLATION &&
	            GetExceptionInformation()->ExceptionRecord->ExceptionInformation[0] == 0
	            ? EXCEPTION_EXECUTE_HANDLER : EXCEPTION_CONTINUE_SEARCH) {
		return true;
	}
}

bool Run()
{
	__try {
		(exec.*Upload::value)(cmd, pixels);
		return correct;
	} __except (GetExceptionCode() == EXCEPTION_ACCESS_VIOLATION ? EXCEPTION_EXECUTE_HANDLER : EXCEPTION_CONTINUE_SEARCH) {
		std::puts("FAIL access violation escaped UploadTex2DZeroStall");
		return false;
	}
}

} // namespace

int main()
{
	ID3D11Device *dev = nullptr;
	if (FAILED(D3D11CreateDevice(nullptr, D3D_DRIVER_TYPE_WARP, nullptr, 0, nullptr, 0,
	                             D3D11_SDK_VERSION, &dev, nullptr, nullptr))) return 2;
	D3D11_TEXTURE2D_DESC desc{};
	desc.Width = kPitch / 4;
	desc.Height = kHeight;
	desc.MipLevels = desc.ArraySize = desc.SampleDesc.Count = 1;
	desc.Format = DXGI_FORMAT_B8G8R8A8_UNORM;
	ID3D11Texture2D *tex = nullptr;
	if (FAILED(dev->CreateTexture2D(&desc, nullptr, &tex))) return 2;
	exec.*Device::value = dev;
	exec.*Context::value = reinterpret_cast<ID3D11DeviceContext *>(&table);
	for (UINT i = 0; i < kBytes; ++i) pixels[i] = static_cast<uint8_t>(i + i / 1024);
	mapped = static_cast<uint8_t *>(VirtualAlloc(nullptr, kBytes, MEM_RESERVE | MEM_COMMIT, PAGE_READWRITE));
	if (!mapped) return 2;
	cmd = {tex, 0, 0, 0, desc.Width, desc.Height, 0, kPitch, 6};
	if (!Run() || maps != 1 || unmaps != 1 || copies != 1 || updates) return 3;
	if (!VirtualFree(mapped + kFaultOffset, 4096, MEM_DECOMMIT)) return 2;
	cmd = {tex, 0, 17, 21, 256, 256, 0, 1024, 4};
	if (!Run() || maps != 2 || unmaps != 2 || copies != 1 || updates != 1) return 4;
	if (!CheckFaultScope()) return 8;
	if (!VirtualAlloc(mapped + kFaultOffset, 4096, MEM_COMMIT, PAGE_READWRITE)) return 2;
	if (!Run() || maps != 3 || unmaps != 3 || copies != 2 || updates != 1) return 5;
	pitch = 512;
	if (!Run() || maps != 4 || unmaps != 4 || copies != 2 || updates != 2) return 6;
	cmd.w = 257;
	if (!Run() || maps != 4 || unmaps != 4 || copies != 2 || updates != 2) return 9;
	VirtualFree(mapped, 0, MEM_RELEASE);
	mapped = nullptr;
	cmd = {tex, 0, 0, 0, desc.Width, desc.Height, 0, kPitch, 6};
	if (!Run() || maps != 5 || unmaps != 5 || copies != 2 || updates != 3) return 7;
	(exec.*Clear::value)();
	exec.*Device::value = nullptr;
	exec.*Context::value = nullptr;
	tex->Release();
	dev->Release();
	std::puts("PASS texture staging: non-writable page, padded rows, recovery, pitch, null mapping and AV scope");
	return 0;
}
