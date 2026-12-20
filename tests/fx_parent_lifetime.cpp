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
#include "sim/fx_parent_lifetime.cpp"
#include <cstddef>
#include <cstdio>
#include <initializer_list>
#include <new>
#include <windows.h>

namespace {
using mc::rw::RwFrame;
using mc::rw::RwMatrix;
using mc::sim::FxSystem;
using mc::sim::FxSystems;
using mc::sim::PreserveFxParents;

RwMatrix Matrix(float x)
{
	RwMatrix m{};
	m.right.x = m.up.y = m.at.z = 1.0f;
	m.pos.x = x;
	return m;
}

RwMatrix *__cdecl CopyStorage()
{
	return new (std::nothrow) RwMatrix;
}

RwMatrix *__cdecl NoStorage()
{
	return nullptr;
}

RwMatrix *__cdecl Compose(RwMatrix *out, const RwMatrix *offset, const RwMatrix *parent)
{
	*out = *offset;
	out->pos.x += parent->pos.x;
	return out;
}

bool ReadAudioPosition(const FxSystem &fx, float &x)
{
	__try {
		x = fx.offset.pos.x;
		if (fx.parent) x += fx.parent->pos.x;
		return true;
	} __except (GetExceptionCode() == EXCEPTION_ACCESS_VIOLATION ? EXCEPTION_EXECUTE_HANDLER : EXCEPTION_CONTINUE_SEARCH) {
		return false;
	}
}

bool Scenario(bool outOfMemory)
{
	auto *frame = static_cast<RwFrame *>(VirtualAlloc(nullptr, 4096, MEM_RESERVE | MEM_COMMIT, PAGE_READWRITE));
	auto *bones = static_cast<RwMatrix *>(VirtualAlloc(nullptr, 4096, MEM_RESERVE | MEM_COMMIT, PAGE_READWRITE));
	if (!frame || !bones) return false;
	frame->modelling = Matrix(81.0f);
	frame->ltm = Matrix(84.0f);
	bones[1] = Matrix(93.0f);
	RwMatrix other = Matrix(13.0f);
	FxSystem a{}, b{}, c{}, d{}, sentinel{};
	a.next = &b; b.next = &c; c.next = &d; d.next = &sentinel;
	a.parent = &frame->modelling; b.parent = &bones[1]; c.parent = &other; d.parent = &frame->ltm;
	sentinel.parent = &bones[2];
	a.offset = b.offset = c.offset = d.offset = Matrix(2.0f);
	a.flags = 0x64;
	FxSystems active{&a, &sentinel, 5};
	const auto before = active.first->parent->pos.x;
	mc::rw::RpHAnimHierarchy hierarchy{};
	hierarchy.pMatrixArray = bones;
	hierarchy.numNodes = 2;
	PreserveFxParents(active, frame, &hierarchy, outOfMemory ? NoStorage : CopyStorage, Compose);
	auto *preserved = a.parent;
	bool ok = (a.flags == (outOfMemory ? 0x64 : 0x65)) && c.parent == &other && sentinel.parent == &bones[2];
	PreserveFxParents(active, frame, &hierarchy, CopyStorage, Compose);
	ok &= a.parent == preserved;
	VirtualFree(frame, 0, MEM_RELEASE);
	VirtualFree(bones, 0, MEM_RELEASE);
	float x = 0;
	const bool aOk = ReadAudioPosition(a, x) && x == before + 2.0f;
	const bool bOk = ReadAudioPosition(b, x) && x == 95.0f;
	const bool cOk = ReadAudioPosition(c, x) && x == 15.0f;
	const bool dOk = ReadAudioPosition(d, x) && x == 86.0f;
	for (const FxSystem *fx : { &a, &b, &d }) {
		ok &= outOfMemory ? fx->parent == nullptr : (fx->parent && (fx->flags & 1u));
		if (fx->flags & 1u) delete fx->parent;
	}
	printf("outOfMemory=%d frame=%d bone=%d unrelated=%d world=%d\n", outOfMemory, aOk, bOk, cOk, dOk);
	return ok && aOk && bOk && cOk && dOk;
}
}

int main()
{
	const bool normal = Scenario(false);
	const bool outOfMemory = Scenario(true);
	return normal && outOfMemory ? 0 : 1;
}
