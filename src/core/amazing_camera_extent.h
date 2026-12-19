// Copyright (c) 2026 Softik Inquisitor (https://t.me/softik_inquisitor). SPDX-License-Identifier: CC-BY-NC-SA-4.0.
#pragma once

#include <stdint.h>

namespace mc {

struct AmazingStartupExtent {
	uint32_t width;
	uint32_t height;
	bool operator==(const AmazingStartupExtent &) const = default;
};

AmazingStartupExtent FitAmazingStartupExtent(AmazingStartupExtent requested, AmazingStartupExtent client);
void PlanAmazingCameraExtent(AmazingStartupExtent requested, AmazingStartupExtent fitted);
void UninstallAmazingCameraExtent();

} // namespace mc
