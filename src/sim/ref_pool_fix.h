// Copyright (c) 2026 Softik Inquisitor (https://t.me/softik_inquisitor). SPDX-License-Identifier: CC-BY-NC-SA-4.0 (see LICENSE).
#pragma once

namespace mc::sim {

// Expands GTA:SA's static 3000-entry CReferences pool (0xBA1768) dynamically and replaces
// full-world panic prunes on overflow with incremental 1/64-slice pruning (~16 ms).
// Automatically skips if RefPoolFix.asi / ModernFpsBoost.asi already patched 0x571BB3.
bool InstallRefPoolFix();

} // namespace mc::sim
