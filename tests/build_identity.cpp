// Copyright (c) 2026 Softik Inquisitor (https://t.me/softik_inquisitor). SPDX-License-Identifier: CC-BY-NC-SA-4.0 (see LICENSE).
#include <cstdio>
#include <cstring>

#define MC_BUILD_VERSION "v1.2-beta"
#define MC_BUILD_COMMIT "0123456789abcdef0123456789abcdef01234567"
#define MC_BUILD_STATE "clean"
#define MC_BUILD_CHANNEL "ci"
#include "core/build_identity.h"

int main()
{
	const char report[] = MC_BUILD_LINE "\n";
	if (!strstr(report, "[MC_BUILD commit=" MC_BUILD_COMMIT " state=clean channel=ci]\n") ||
	    !strstr(report, "[MC_VERSION version=v1.2-beta]\n")) {
		puts("FAIL incompatible report identity");
		return 1;
	}
	return 0;
}
