// Copyright (c) 2026 Softik Inquisitor (https://t.me/softik_inquisitor). SPDX-License-Identifier: CC-BY-NC-SA-4.0 (see LICENSE).
#include "sim/renderer_opt.h"
#include <cstdio>

namespace {
int ids[520]{}, count = 0;

void Request(int id, int flags)
{
	if (flags != 0 || count < 0 || count >= 520) count = -1;
	else ids[count++] = id;
}
}

int main()
{
	using namespace mc::sim;
	// #179845, frame 4412. The world scan precedes the client script's synchronous 038B.
	SectorHandoff batch;
	uint8_t priority = 0;
	for (int i = 0; i < 7; ++i) {
		if (!ShouldRequestSectorModel(true, false, false, priority, batch.Pending(count))) return 2;
		const int midR = 13532 + i;
		if (!batch.Hold(midR, 1, 0, Request)) Request(midR, 0);
	}
	if (ShouldRequestSectorModel(false, false, false, priority, batch.Pending(count))) return 4;
	Request(404, 0);
	const int waited = count;
	const int urgent = ids[0];
	count = 0;
	batch.Flush(Request);
	printf("038B queue=%d first=%d map handed back=%d\n", waited, urgent, count);
	if (waited != 1 || urgent != 404 || count != 7) return 1;
	for (int i = 0; i < 7; ++i) if (ids[i] != 13532 + i) return 3;
	batch.Flush(Request);
	if (count != 7 || batch.Pending(0) != 0 || batch.Pending(12) != 12) return 5;
	for (unsigned type = 0; type < 8; ++type) {
		for (unsigned state = 0; state < 6; ++state) {
			if (batch.Hold(30000, type, state, Request) != (state == 0 && (type == 1 || type == 5))) return 6;
		}
	}
	if (batch.Hold(-1, 1, 0, Request) || batch.Hold(65535, 1, 0, Request)) return 7;
	batch.Flush(Request);
	if (count != 9 || ids[7] != 30000 || ids[8] != 30000) return 8;
	count = 0;
	for (int i = 0; i < 300; ++i) {
		if (!batch.Hold(i, 1, 0, Request)) Request(i, 0);
	}
	batch.Flush(Request);
	if (count != 300 || !batch.overflow) return 9;
	for (int i = 0; i < count; ++i) if (ids[i] != i) return 10;
	return 0;
}
