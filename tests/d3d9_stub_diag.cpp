// Copyright (c) 2026 Softik Inquisitor. SPDX-License-Identifier: CC-BY-NC-SA-4.0 (see LICENSE).
#include <cstdio>
#include <cstring>
#include <initializer_list>
#include <thread>
#include <vector>
#include "gfx/d3d9_stub_diag.h"

// d3d9_stub_diag.h reports through mc::LogWarn; the host test provides the sink.
namespace mc {
void LogWarn(const char *, ...) {}
}

using mc::gfx::D3D9IgnoredCall;
using mc::gfx::D3D9IgnoredCallLog;
using mc::gfx::D3D9IgnoredCallNote;

static int failures;
static void Check(bool value, const char *message)
{
	if (!value) { ++failures; std::printf("FAIL %s\n", message); }
}

int main()
{
	const D3D9IgnoredCall all[] = {
		D3D9IgnoredCall::kProcessVertices, D3D9IgnoredCall::kSetSoftwareVertexProcessing,
		D3D9IgnoredCall::kSetClipPlane, D3D9IgnoredCall::kSetPaletteEntries,
	};

	// Every stub must explain itself, and no two explanations may be the same sentence: a log line
	// that cannot be told apart from another one is as useless as no line at all.
	for (const D3D9IgnoredCall a : all) {
		const char *na = D3D9IgnoredCallNote(a);
		Check(na && na[0], "every ignored call has a note");
		for (const D3D9IgnoredCall b : all) {
			if (a >= b) continue;
			Check(std::strcmp(na, D3D9IgnoredCallNote(b)) != 0, "ignored-call notes are distinct");
		}
	}

	// Exactly one report per entry point.
	{
		D3D9IgnoredCallLog log;
		Check(log.Claim(D3D9IgnoredCall::kProcessVertices), "the first call reports itself");
		Check(!log.Claim(D3D9IgnoredCall::kProcessVertices), "a repeated call stays quiet");
		Check(!log.Claim(D3D9IgnoredCall::kProcessVertices), "and keeps staying quiet");
		Check(log.Claim(D3D9IgnoredCall::kSetClipPlane), "another entry point still reports once");
		Check(!log.Claim(D3D9IgnoredCall::kSetClipPlane), "then stays quiet on its own");
		Check(log.Claim(D3D9IgnoredCall::kSetPaletteEntries), "a third entry point reports");
		Check(log.Claim(D3D9IgnoredCall::kSetSoftwareVertexProcessing), "a fourth entry point reports");
		for (const D3D9IgnoredCall a : all) {
			Check(!log.Claim(a), "every entry point is claimed exactly once");
		}
	}

	// Note() is the call the device stubs make: it claims and reports in one step.
	{
		D3D9IgnoredCallLog log;
		Check(log.Note(D3D9IgnoredCall::kSetClipPlane), "the first Note() reports");
		Check(!log.Note(D3D9IgnoredCall::kSetClipPlane), "a repeated Note() stays quiet");
	}

	// The mask is claimed with fetch_or, so a first hit from several threads at the same time still
	// produces a single winner - the failure mode a plain bool would have (duplicate log lines).
	{
		D3D9IgnoredCallLog log;
		std::atomic<int> winners{ 0 };
		std::vector<std::thread> threads;
		for (int i = 0; i < 8; ++i) {
			threads.emplace_back([&log, &winners] {
				for (int k = 0; k < 64; ++k)
					if (log.Claim(D3D9IgnoredCall::kProcessVertices)) winners.fetch_add(1);
			});
		}
		for (std::thread &t : threads) t.join();
		Check(winners.load() == 1, "eight threads racing on one stub produce one report");
	}

	// Bits are independent: claiming one entry point must not silence another.
	{
		D3D9IgnoredCallLog log;
		Check(log.Claim(D3D9IgnoredCall::kSetClipPlane), "clip plane claims");
		Check(log.Claim(D3D9IgnoredCall::kSetPaletteEntries), "palette is unaffected by the clip plane claim");
		Check(!log.Claim(D3D9IgnoredCall::kSetPaletteEntries), "palette is claimed only once");
	}

	if (!failures) std::puts("Ignored D3D9 stubs: PASS");
	return failures ? 1 : 0;
}
