// Copyright (c) 2026 Softik Inquisitor (https://t.me/softik_inquisitor). SPDX-License-Identifier: CC-BY-NC-SA-4.0 (see LICENSE).
#pragma once

#ifndef MC_BUILD_COMMIT
#define MC_BUILD_COMMIT "unknown"
#define MC_BUILD_STATE "unknown"
#define MC_BUILD_CHANNEL "unknown"
#endif

#ifndef MC_BUILD_VERSION
#define MC_BUILD_VERSION "unknown"
#endif

#define MC_BUILD_LINE "[MC_BUILD commit=" MC_BUILD_COMMIT " state=" MC_BUILD_STATE " channel=" MC_BUILD_CHANNEL "]" \
                      "\n[MC_VERSION version=" MC_BUILD_VERSION "]"
