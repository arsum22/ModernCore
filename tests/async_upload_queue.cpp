// Copyright (c) 2026 Softik Inquisitor (https://t.me/softik_inquisitor). SPDX-License-Identifier: CC-BY-NC-SA-4.0 (see LICENSE).
#include "gfx/async_upload_queue.h"

#include <cstdio>

int main()
{
	mc::gfx::AsyncUploadQueue<int> queue;
	int failures = 0;
	const auto check = [&](bool ok, const char *label) {
		if (!ok) { ++failures; std::printf("FAIL %s\n", label); }
	};
	for (int i = 0; i < 32; ++i) queue.Push(int{i});
	auto first = queue.Take();
	check(!queue.HasPending() && first.size() == 32 && first.front() == 0 && first.back() == 31,
	      "detached batch keeps FIFO order and clears the pending flag");
	const auto firstCapacity = first.capacity();
	queue.Push(32);
	queue.Push(33);
	queue.Recycle(first);
	check(queue.HasPending(), "recycling preserves arrivals during a drain");
	auto second = queue.Take();
	check(second.size() == 2 && second[0] == 32 && second[1] == 33, "new arrivals stay in FIFO order");
	queue.Recycle(second);
	queue.Push(34);
	auto third = queue.Take();
	check(third.size() == 1 && third.front() == 34, "recycled storage carries only new operations");
	check(third.capacity() >= firstCapacity, "new batches reuse the detached vector's reserved capacity");
	queue.Recycle(third);
	check(queue.Take().empty() && !queue.HasPending(), "empty take produces no operations");
	return failures != 0;
}
