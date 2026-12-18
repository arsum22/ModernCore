// Copyright (c) 2026 Softik Inquisitor (https://t.me/softik_inquisitor). SPDX-License-Identifier: CC-BY-NC-SA-4.0 (see LICENSE).
#include "core/frame_spikes.h"
#include <cstdio>

int main()
{
	int failures = 0;
	auto check = [&](bool ok, const char *reason) {
		if (!ok) {
			printf("FAIL %s\n", reason);
			++failures;
		}
	};
	using mc::IsFrameSpike;
	check(!IsFrameSpike(33.3f, 18.0f, 30), "paced full tick at 100 Hz subtick setting");
	check(!IsFrameSpike(33.3f, 15.0f, 30), "debug sim slot");
	check(!IsFrameSpike(16.7f, 12.0f, 60), "debug render slot");
	check(IsFrameSpike(520.0f, 12.0f, 60), "keep long gaps in debug even outside render log window");
	check(IsFrameSpike(15.0f, 15.0f, 100) && !IsFrameSpike(14.9f, 15.0f, 100), "sim threshold");
	unsigned recorded = 0;
	for (unsigned i = 0; i < 899; ++i) {
		const float dtMs = i == 898 ? 52.22f : 33.34f;
		if (recorded < 32 && IsFrameSpike(dtMs, 12.0f, 30))
			++recorded;
	}
	check(recorded == 1, "debug spike list filled before the late stall");
	using mc::IsRenderSpike;
	using mc::IsReportHitch;
	// Report 113749, 30 FPS in focus. Ordinary frames consumed the log cooldown.
	check(!IsRenderSpike(32.7f, 30), "early capped frame");
	check(!IsRenderSpike(33.3f, 30), "steady capped frame");
	check(!IsRenderSpike(34.0f, 30), "timer jitter");
	check(!IsRenderSpike(16.8f, 60), "60 FPS");
	check(!IsRenderSpike(13.5f, 75), "75 FPS");
	check(IsRenderSpike(35.0f, 30), "missed deadline");
	check(IsRenderSpike(52.22f, 30) && IsReportHitch(52.22f, 33.3f, 30), "actual long frame");
	check(!IsReportHitch(50.0f, 50.0f, 20), "20 FPS hard threshold");
	check(!IsReportHitch(100.8f, 5.0f, 10), "cap change with fast previous average");
	check(IsReportHitch(105.0f, 100.0f, 10), "slow frame at 10 FPS");
	check(IsRenderSpike(12.0f, 0) && IsRenderSpike(12.0f, 144), "uncapped or high refresh");
	check(!IsRenderSpike(11.9f, 0) && !IsRenderSpike(500.0f, 0), "render window");
	check(IsReportHitch(45.0f, 40.0f, 0) && !IsReportHitch(44.9f, 40.0f, 0), "hard threshold");
	check(IsReportHitch(30.0f, 6.0f, 0) && !IsReportHitch(30.0f, 7.0f, 0), "relative threshold");
	check(!IsReportHitch(1500.0f, 1.0f, 10), "pause");
	printf("Frame spikes: %d failures\n", failures);
	return failures ? 1 : 0;
}
