// Copyright (c) 2026 Softik Inquisitor (https://t.me/softik_inquisitor). SPDX-License-Identifier: CC-BY-NC-SA-4.0 (see LICENSE).
#pragma once

namespace mc::sim {

// Arizona RP ONLY: atomic main-thread caches for GetModuleHandleA/W and GetFileAttributesA/W.
// Note: GetAsyncKeyState is intentionally NOT hooked because bit 0x0001 has kernel read-and-clear
// edge semantics across distinct callers in the same frame (hooking it breaks CEF/inventory ESC close).
void InstallArizonaApiCaches();

} // namespace mc::sim
