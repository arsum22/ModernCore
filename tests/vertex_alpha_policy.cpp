// Copyright (c) 2026 Softik Inquisitor (https://t.me/softik_inquisitor). SPDX-License-Identifier: CC-BY-NC-SA-4.0 (see LICENSE).
#include "retained/vertex_alpha.h"

#include <stdio.h>

using namespace mc::retained;

int main()
{
	puts("[vertex_alpha_policy]");
	int failures = 0;
	const auto check = [&failures](bool ok, const char *label) {
		if (!ok) { ++failures; printf("  FAIL: %s\n", label); }
	};
	check(VertAlphaBlends(true, true), "vertex alpha with prelighting blends");
	check(!VertAlphaBlends(true, false), "vertex alpha without prelighting stays opaque");
	check(!VertAlphaBlends(false, true), "no vertex alpha never blends because of the prelit flag");
	check(!VertAlphaBlends(false, false), "nothing to blend");
	for (int va = 0; va < 2; ++va)
		for (int prelit = 0; prelit < 2; ++prelit)
			check(VertAlphaBlends(va != 0, prelit != 0) == (va != 0 && prelit != 0),
			      "the predicate is exactly the conjunction of both inputs");
	if (failures) { printf("[vertex_alpha_policy] %d failure(s)\n", failures); return 1; }
	puts("[vertex_alpha_policy] OK");
	return 0;
}
