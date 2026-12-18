// Copyright (c) 2026 Softik Inquisitor (https://t.me/softik_inquisitor). SPDX-License-Identifier: CC-BY-NC-SA-4.0 (see LICENSE).
#include "gfx/d3d11_device9.h"
#include "core/debug_diag.h"
#include <cstdio>
#include <cstdlib>
#include <new>

static bool denyMetadata = false;
static unsigned recycled = 0;
static size_t lastSize = 0;

void *operator new(size_t n, const std::nothrow_t &) noexcept
{
	if (denyMetadata) return nullptr;
	return ::operator new(n);
}

namespace mc {
DiagCounters &Diag() { static DiagCounters d{}; return d; }
bool ShouldLogAnomaly(std::atomic<uint32_t> &, uint32_t) { return false; }
void LogWarn(const char *, ...) {}
std::atomic<bool> g_debugSessionActive{ false };
void DebugSessionRecordBlitGamma() {}
namespace gfx {
void RawByteBufRecycle(uint8_t *p, size_t n) noexcept
{
	++recycled;
	lastSize = n;
	delete[] p;
}
void HbaoPass::ReleaseTargets() {}
void D3D11Executor::InvalidateReplayCache() {}
void D3D11Executor::InvalidateReplayCl() {}
void D3D11Executor::ReleaseHudLayers() {}
void D3D11Executor::ReleaseSmallOffSnaps() {}
void D11Surface9::AddRefPrivate() {}
void D11Surface9::ReleasePrivate() {}
}
}

#include "../src/gfx/d3d11_cmd_buffer.cpp"

int main()
{
	using namespace mc::gfx;
	FrameCmdBuffer cmd;
	int failures = 0;
	const auto check = [&](bool ok, const char *label) {
		if (!ok) { ++failures; std::printf("FAIL %s\n", label); }
	};
	for (unsigned pass = 0; pass < 3; ++pass) {
		cmd.Reset(pass + 1);
		const size_t size = 262144u << pass;
		auto *data = new uint8_t[size];
		data[0] = 17;
		data[size - 1] = 33;
		denyMetadata = pass != 0;
		const bool emitted = EmitPooledTex2D(cmd, nullptr, nullptr, 0, 0, 0, 256, 256u << pass, 1024, 0, data, size);
		denyMetadata = false;
		check(recycled == pass && cmd.ArenaBytes() == 0, "no early release or extra texture copy");
		check(emitted && cmd.CmdBytes() == sizeof(CmdHeader) + sizeof(CmdUploadTex2D), "queued texture despite descriptor OOM");
		if (emitted && cmd.CmdBytes()) {
			auto &op = *reinterpret_cast<const CmdUploadTex2D *>(cmd.CmdData() + sizeof(CmdHeader));
			const auto *pixels = op.extData ? op.extData : cmd.ArenaPtr(op.arenaOff);
			check(pixels == data && pixels[0] == 17 && pixels[size - 1] == 33, "queued data intact");
			if (pass != 2) {
				cmd.ReleaseRetainedSlot(op.retainIdx);
				cmd.ReleaseRetainedSlot(op.retainIdx);
				check(recycled == pass + 1, "early release exactly once");
			}
		}
		cmd.ReleaseRetained();
		check(recycled == pass + 1 && lastSize == size, "discard recycles original allocation exactly once");
	}
	cmd.Reset(4);
	const unsigned prior = recycled;
	for (unsigned i = 0; i < 1100; ++i) {
		const size_t bytes = 64u + i;
		auto *data = new uint8_t[bytes];
		data[0] = static_cast<uint8_t>(i);
		check(EmitPooledTex2D(cmd, nullptr, nullptr, 0, 0, 0, bytes, 1, bytes, 0, data, bytes), "record across vector growth");
	}
	for (unsigned i = 0; i < 1100; i += 2) {
		cmd.ReleaseRetainedSlot(i);
		check(lastSize == 64u + i, "size survives relocation");
	}
	check(recycled == prior + 550u, "only selected uploads retired");
	cmd.Reset(5);
	check(recycled == prior + 1100u && lastSize == 1163u, "reset retires remaining uploads");
	printf("pooled uploads: %d failures\n", failures);
	return failures != 0;
}
