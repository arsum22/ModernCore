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
#include "gfx/d3d11_cmd_stream.h"
#include <d3dcompiler.h>
#include <cstdio>

namespace {
using mc::gfx::D3D11Executor;
struct Fixture {
	friend bool Retry(Fixture, D3D11Executor &, ID3D11Device *, const std::vector<uint8_t> &);
};
template<auto DeviceMember, auto GetLayout>
struct Access {
	friend bool Retry(Fixture, D3D11Executor &exec, ID3D11Device *dev, const std::vector<uint8_t> &bytecode)
	{
		const D3DVERTEXELEMENT9 elems[] = {
			{ 0, 0, D3DDECLTYPE_FLOAT4, 0, D3DDECLUSAGE_POSITION, 0 },
			D3DDECL_END()
		};
		exec.*DeviceMember = dev;
		if ((exec.*GetLayout)(elems, 1, { 0 }, 2, nullptr)) return false;
		auto *layout = (exec.*GetLayout)(elems, 1, bytecode, 2, nullptr);
		return layout && (exec.*GetLayout)(elems, 1, bytecode, 2, nullptr) == layout;
	}
};
template struct Access<&D3D11Executor::m_dev, &D3D11Executor::GetInputLayout>;
}

int main()
{
	ID3D11Device *dev = nullptr;
	if (FAILED(D3D11CreateDevice(nullptr, D3D_DRIVER_TYPE_WARP, nullptr, 0, nullptr, 0,
	                            D3D11_SDK_VERSION, &dev, nullptr, nullptr))) return 2;
	const char hlsl[] = "float4 main(float4 pos : POSITION0) : SV_Position { return pos; }";
	ID3DBlob *blob = nullptr;
	if (FAILED(D3DCompile(hlsl, sizeof(hlsl) - 1, nullptr, nullptr, nullptr, "main", "vs_4_0",
	                      0, 0, &blob, nullptr))) {
		dev->Release();
		return 3;
	}
	const auto *start = static_cast<const uint8_t *>(blob->GetBufferPointer());
	const std::vector<uint8_t> bytecode(start, start + blob->GetBufferSize());
	blob->Release();
	auto *exec = new D3D11Executor;
	const bool retried = Retry(Fixture{}, *exec, dev, bytecode);
	exec->Shutdown();
	delete exec;
	dev->Release();
	puts(retried ? "input_layout_retry: PASS" : "FAIL input layout not retried or not cached");
	return retried ? 0 : 1;
}
