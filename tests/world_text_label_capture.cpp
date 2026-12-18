// Copyright (c) 2026 Softik Inquisitor (https://t.me/softik_inquisitor). SPDX-License-Identifier: CC-BY-NC-SA-4.0 (see LICENSE).
#include "gfx/d3d11_device9.h"
#include <cstdio>
#include <cstring>

namespace mc::gfx {
class WorldTextDevice {
public:
	bool IsRenderingToMainTarget() const { return true; }
	uint64_t CurrentFrameId() const { return 1u; }
	bool GetLast3DEyePos(float *) const { return true; }
	WorldTextAnchor *GetSubmittedWorldTextSlice(uint32_t, uint32_t &) { return nullptr; }
	uint32_t SubmitWorldTextBatch(const WorldTextAnchor *anchors, uint32_t count,
	                             const char *labelText = nullptr, uint32_t labelTextBytes = 0u)
	{
		if (count == 1u) {
			if (labelText)
				copied = labelTextBytes == sizeof(text) && memcmp(labelText, text, sizeof(text)) == 0;
			else
				copied = strcmp(anchors[0].text, text) == 0;
		}
		return UINT32_MAX;
	}
	char text[4096]{};
	bool copied = false;
};
}

#define ProxyD3D11Device9 WorldTextDevice
#include "../src/retained/world_text_bridge.cpp"
#undef ProxyD3D11Device9

namespace mc {
Config g_cfg{};
uint32_t GetMaxFps() { return 0u; }
const SampInfo &ScanSampModule() { static SampInfo info{}; return info; }
DegradeLevel SentinelLevel() { return DegradeLevel::kL5FullUltra; }
void SentinelPromoteToL5() {}
void SentinelStepDown(const char *) {}
const EnvInfo &SentinelEnv() { static EnvInfo env{}; return env; }
void LogInfo(const char *, ...) {}
void LogWarn(const char *, ...) {}
bool PatchTrampoline(uintptr_t, size_t, const uint8_t *, void *, void **) { return false; }
}

namespace mc::sim {
void PureStaticLosQueryBatch(const float *, const LosRayInput *, uint32_t count, uint8_t *visible)
{
	memset(visible, 1, count);
}
}

int main()
{
	mc::gfx::WorldTextDevice dev{};
	memset(dev.text, 'A', sizeof(dev.text) - 1u);
	dev.text[sizeof(dev.text) - 2u] = 'Z';
	mc::retained::g_dev = &dev;
	const float pos[3]{};
	mc::retained::StageLabelSeh(pos, dev.text, 0xFFFFFFFFu, 1, 0u);
	mc::retained::FlushLabelsSeh();
	if (!dev.copied) {
		std::fputs("World text capture lost the tail of the label\n", stderr);
		return 1;
	}
	std::puts("world_text_label_capture: PASS");
}
