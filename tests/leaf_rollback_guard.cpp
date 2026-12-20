// Copyright (c) 2026 Softik Inquisitor (https://t.me/softik_inquisitor). SPDX-License-Identifier: CC-BY-NC-SA-4.0 (see LICENSE).
#include "retained/draw_rollback.h"
#include <vector>

struct Device {
	int texture = 7;
	int restores = 0;
	void RestoreProxyTex0IfDirty() { texture = 7; ++restores; }
};

int main()
{
	Device dev;
	std::vector<int> draws{42};
	auto capture = [&](bool reject) {
		mc::retained::DrawRollback rollback{draws, dev, static_cast<uint32_t>(draws.size())};
		dev.texture = 11;
		draws.push_back(1);
		if (reject) return;
		draws.push_back(2);
		rollback.armed = false;
	};
	capture(true);
	if (draws != std::vector<int>{42} || dev.texture != 7 || dev.restores != 1) return 1;
	capture(false);
	return draws != std::vector<int>{42, 1, 2} || dev.texture != 11 || dev.restores != 1;
}
