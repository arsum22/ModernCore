// Copyright (c) 2026 Softik Inquisitor (https://t.me/softik_inquisitor). SPDX-License-Identifier: CC-BY-NC-SA-4.0 (see LICENSE).
#pragma once

#include <bit>
#include <cstdint>
#include <cstdio>
#include <string>

namespace mc {

// [RenderThread / SimThread under session lock -> report worker] 64 bins per octave.
// Use the observed upper endpoint, so a percentile never exceeds the slowest real sample.
struct DebugLatency {
	struct Bin { uint32_t n = 0, high = 0; };
	Bin bins[27 * 64]{};
	uint32_t count = 0, dropped = 0, stalls = 0, worst = 0;
	uint64_t totalUs = 0, stalledUs = 0;

	void Record(float ms)
	{
		if (!(ms > 0.0f && ms < 4294967.0f)) { ++dropped; return; }
		const auto us = static_cast<uint32_t>(ms * 1000.0 + 0.5);
		if (!us) { ++dropped; return; }
		const unsigned bits = static_cast<unsigned>(std::bit_width(us));
		const unsigned shift = bits > 7 ? bits - 7 : 0;
		auto &b = bins[shift * 64 + (us >> shift)];
		++b.n;
		if (us > b.high) b.high = us;
		++count;
		totalUs += us;
		if (us > worst) worst = us;
		if (us >= 50000) { ++stalls; stalledUs += us; }
	}

	uint32_t Quantile(unsigned permille) const
	{
		if (!count || !permille || permille > 1000) return 0;
		uint64_t rank = (static_cast<uint64_t>(count) * permille + 999) / 1000;
		for (auto &b : bins) {
			if (b.n >= rank) return b.high;
			rank -= b.n;
		}
		return 0;
	}

	void Append(std::string &out, const char *stream) const
	{
		const uint32_t p99 = Quantile(990), p999 = Quantile(999);
		char line[384];
		sprintf_s(line, "[MC_LATENCY stream=%s n=%u skipped=%u p50Us=%u p95Us=%u p99Us=%u p999Us=%u "
		          "maxUs=%u low1=%.2f low01=%.2f stalls50=%u stallUs=%llu totalUs=%llu]\n",
		          stream, count, dropped, Quantile(500), Quantile(950), p99, p999, worst,
		          count >= 100 && p99 ? 1e6 / p99 : -1.0, count >= 1000 && p999 ? 1e6 / p999 : -1.0,
		          stalls, static_cast<unsigned long long>(stalledUs), static_cast<unsigned long long>(totalUs));
		out += line;
	}
};

struct DebugGpuSpans {
	double sum[5]{}, peak[5]{};
	uint32_t seq[5]{}, samples = 0, invalid = 0, full = 0;

	void Record(uint32_t frameSeq, const double *ms, bool saturated)
	{
		if (!ms) { ++invalid; return; }
		if (saturated) { ++full; return; }
		++samples;
		for (unsigned i = 0; i < 5; ++i) {
			sum[i] += ms[i];
			if (ms[i] > peak[i]) { peak[i] = ms[i]; seq[i] = frameSeq; }
		}
	}

	void Append(std::string &out) const
	{
		char line[192];
		sprintf_s(line, "[MC_GPU samples=%u invalid=%u saturated=%u source=async_sim_spans]\n", samples, invalid, full);
		out += line;
		if (!samples) return;
		static constexpr const char *passes[] = {"retained", "skin", "custom", "ffp", "offscreen"};
		for (unsigned i = 0; i < 5; ++i) {
			sprintf_s(line, "  pass=%s meanMs=%.4f peakMs=%.4f peakSeq=%u\n", passes[i], sum[i] / samples, peak[i], seq[i]);
			out += line;
		}
	}
};

} // namespace mc
