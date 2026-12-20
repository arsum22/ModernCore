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
#include "core/rw_types.h"
#include "sim/rw_math_opt.cpp"
#include <cstdio>
#include <malloc.h>

namespace {
using mc::rw::RwFrame;
using mc::sim::SyncHierarchyLtm;

void Init(RwFrame &f, RwFrame *parent, uint8_t flags)
{
	f.object.parent = parent;
	f.object.privateFlags = flags;
	f.modelling.right.x = f.modelling.up.y = f.modelling.at.z = 1.0f;
	f.modelling.pos.x = 1.0f;
	f.ltm = f.modelling;
	f.ltm.pos.x = 100.0f;
}

bool MixedDirty()
{
	RwFrame root{}, a{}, b{}, c{}, d{}, e{}, outside{};
	Init(root, nullptr, 0x0B);
	Init(a, &root, 0x0C);
	Init(b, &root, 0x08);
	Init(c, &a, 0x08);
	Init(d, &a, 0x0C);
	Init(e, &b, 0x04);
	Init(outside, nullptr, 0x0F);
	root.child = &a;
	root.next = &outside;
	a.next = &b;
	a.child = &c;
	c.next = &d;
	b.child = &e;
	SyncHierarchyLtm(&root, 0);
	if (root.object.privateFlags != 0x0A || a.object.privateFlags != 8 || b.object.privateFlags != 8 ||
	    c.object.privateFlags != 8 || d.object.privateFlags != 8 || e.object.privateFlags != 0) return false;
	if (a.ltm.pos.x != 101 || c.ltm.pos.x != 102 || d.ltm.pos.x != 102 ||
	    b.ltm.pos.x != 100 || e.ltm.pos.x != 101) return false;
	root.object.privateFlags |= 5;
	SyncHierarchyLtm(&root, 0);
	return root.ltm.pos.x == 1 && a.ltm.pos.x == 2 && b.ltm.pos.x == 2 && c.ltm.pos.x == 3 &&
	       d.ltm.pos.x == 3 && e.ltm.pos.x == 3 && root.object.privateFlags == 0x0A &&
	       outside.object.privateFlags == 0x0F && outside.ltm.pos.x == 100;
}

// Each fork leaves one sibling pending. The 65th sibling itself has a deep child chain.
constexpr int kDepth = 8192;
RwFrame spine[67]{}, side[65]{}, deep[kDepth]{};
DWORD WINAPI SmallStack(void *)
{
	ULONG exceptionStack = 8192;
	if (!SetThreadStackGuarantee(&exceptionStack)) return 6;
	__try {
		SyncHierarchyLtm(spine, 0);
	} __except (GetExceptionCode() == EXCEPTION_STACK_OVERFLOW ? EXCEPTION_EXECUTE_HANDLER : EXCEPTION_CONTINUE_SEARCH) {
		_resetstkoflw();
		return 2;
	}
	return deep[kDepth - 1].ltm.pos.x == kDepth + 66 && spine[66].ltm.pos.x == 67 &&
	       side[0].ltm.pos.x == 2 && side[64].ltm.pos.x == 66 ? 0 : 3;
}
}

int main()
{
	if (!MixedDirty()) return 1;
	Init(spine[0], nullptr, 5);
	for (int i = 1; i <= 66; ++i) {
		Init(spine[i], &spine[i - 1], 0);
		spine[i - 1].child = &spine[i];
		if (i <= 65) {
			Init(side[i - 1], &spine[i - 1], 0);
			spine[i].next = &side[i - 1];
		}
	}
	RwFrame *parent = &side[64];
	for (RwFrame &f : deep) {
		Init(f, parent, 0);
		parent->child = &f;
		parent = &f;
	}
	HANDLE thread = CreateThread(nullptr, 65536, SmallStack, nullptr, STACK_SIZE_PARAM_IS_A_RESERVATION, nullptr);
	if (!thread) return 4;
	DWORD exitCode = 5;
	if (WaitForSingleObject(thread, 10000) == WAIT_OBJECT_0)
		GetExitCodeThread(thread, &exitCode);
	CloseHandle(thread);
	if (exitCode == 2) std::puts("FAIL: RenderWare matrix traversal exhausted the thread stack");
	if (exitCode == 0) std::puts("PASS: mixed branches, subtree boundary and deep frame hierarchy");
	return static_cast<int>(exitCode);
}
