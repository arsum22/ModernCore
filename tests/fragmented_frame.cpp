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
#include "core/sentinel.h"
#include "gfx/d3d11_device9.h"
#include <cstdio>

using namespace mc::gfx;

namespace {
constexpr unsigned kMiB = 1u << 20;
static void *g_reservations[2048];
static uint8_t g_data[32768];

bool Record(FrameCmdBuffer &frame, unsigned end)
{
	const auto start = end - sizeof(g_data);
	frame.Reset(end);
	const auto initial = (std::min)(start, 4u * kMiB);
	if (frame.AllocArena(nullptr, initial) != 0) return false;
	frame.ArenaPtrMut(0)[0] = 0xaa;
	frame.ArenaPtrMut(initial - 1)[0] = 0xbb;

	// Split free VA into <2 MiB holes without committing pages or touching other processes.
	unsigned count = 0;
	for (uint64_t p = 2 * kMiB; p <= UINT32_MAX; p += 2 * kMiB) {
		if (auto *block = VirtualAlloc(reinterpret_cast<void *>(static_cast<uintptr_t>(p)),
		                               65536, MEM_RESERVE, PAGE_NOACCESS))
			g_reservations[count++] = block;
	}
	const unsigned freeMb = mc::SentinelQueryFreeVaMB();
	while (frame.ArenaBytes() < start) {
		const size_t remaining = start - frame.ArenaBytes();
		if (frame.AllocArena(g_data, (std::min)(remaining, sizeof(g_data))) == FrameCmdBuffer::kInvalidArenaOff) break;
	}
	const auto off = frame.AllocArena(g_data, sizeof(g_data));
	printf("end=%u freeMB=%u holes=%u offset=%u replay=%d\n", end, freeMb, count, off, frame.CanReplay());
	bool ok = count && off == start && frame.CanReplay() && frame.ArenaBytes() == end;
	if (ok) {
		ok &= !frame.ArenaPtr(initial - 1, 2) && frame.ArenaPtr(start, sizeof(g_data));
		for (unsigned i = 0; i < 128; ++i) {
			if (frame.AllocArena(g_data, sizeof(g_data)) != end + i * sizeof(g_data)) ok = false;
		}
		ok &= frame.CanReplay() && frame.ArenaPtr(0)[0] == 0xaa && frame.ArenaPtr(initial - 1)[0] == 0xbb;
		for (unsigned i = 0; i <= 128 && ok; ++i) {
			const unsigned pos = start + i * sizeof(g_data);
			ok = frame.ArenaPtr(pos) && !memcmp(g_data, frame.ArenaPtr(pos), sizeof(g_data)) &&
			     frame.ArenaPtr(pos + 1701) == frame.ArenaPtr(pos) + 1701;
		}
		const auto used = frame.ArenaBytes();
		ok &= !frame.ArenaPtr(used) && !frame.ArenaPtr(UINT32_MAX);
		ok &= frame.AllocArena(nullptr, 128 * kMiB) == FrameCmdBuffer::kInvalidArenaOff &&
		      !frame.CanReplay() && frame.ArenaBytes() == used && frame.ArenaPtr(start)[17] == g_data[17];
	}
	while (count) VirtualFree(g_reservations[--count], 0, MEM_RELEASE);
	frame.Reset(end + 1);
	return ok && frame.CanReplay() && !frame.ArenaPtr(start) && frame.AllocArena(g_data, 17) == 0 &&
	       frame.AllocArena(g_data, 13) == 32 && !memcmp(g_data, frame.ArenaPtr(32), 13);
}
}

int main()
{
	for (unsigned i = 0; i < sizeof(g_data); ++i) g_data[i] = static_cast<uint8_t>(i);
	FrameCmdBuffer a, b;
	bool ok = Record(a, 4226912);
	ok &= Record(b, 9470400);
	ok &= Record(a, 4226912);
	a.Reset(10);
	ok &= a.AllocArena(nullptr, 6 * kMiB) == 0 && a.CanReplay();
	for (unsigned i = 0; i < 241; ++i) b.Reset(i);
	ok &= b.AllocArena(g_data, sizeof(g_data)) == 0 && b.CanReplay();
	return ok ? 0 : 1;
}
