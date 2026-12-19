// Copyright (c) 2026 Softik Inquisitor (https://t.me/softik_inquisitor). SPDX-License-Identifier: CC-BY-NC-SA-4.0 (see LICENSE).
#include "gfx/async_upload_queue.h"

#include <cstdio>
#include <stdexcept>
#include <thread>

namespace {
constexpr DWORD kTestFault = 0xE0420105;
enum class Fault { None, Cpp, Structured };

struct Upload {
	int value;
	Fault fault = Fault::None;

	explicit Upload(int value, Fault fault = Fault::None) : value(value), fault(fault) {}
	Upload(Upload &&src) : value(src.value), fault(src.fault)
	{
		if (fault == Fault::Cpp) throw std::runtime_error("upload move");
		if (fault == Fault::Structured) RaiseException(kTestFault, 0, 0, nullptr);
	}
};
using Queue = mc::gfx::AsyncUploadQueue<Upload>;

template<auto Lock> struct LockAccess {
	friend SRWLOCK &QueueLock(Queue &queue) { return queue.*Lock; }
};
template struct LockAccess<&Queue::m_lock>;
SRWLOCK &QueueLock(Queue &);

bool LockReleased(Queue &queue)
{
	bool acquired = false;
	std::thread worker([&] {
		auto &lock = QueueLock(queue);
		acquired = TryAcquireSRWLockExclusive(&lock) != FALSE;
		if (acquired) ReleaseSRWLockExclusive(&lock);
	});
	worker.join();
	return acquired;
}

bool PushWithStructuredFault(Queue &queue, Upload &upload, size_t bytes)
{
	__try {
		queue.Push(std::move(upload), bytes);
	} __except (GetExceptionCode() == kTestFault ? EXCEPTION_EXECUTE_HANDLER : EXCEPTION_CONTINUE_SEARCH) {
		return true;
	}
	return false;
}

struct Owner {
	unsigned references = 0;
	void AddRefPrivate() { ++references; }
	void ReleasePrivate() { --references; }
};


bool PushOwnedWithStructuredFault(Queue &queue, Upload &upload, Owner &owner)
{
	__try {
		queue.PushRetainingOwner(std::move(upload), owner);
	} __except (GetExceptionCode() == kTestFault ? EXCEPTION_EXECUTE_HANDLER : EXCEPTION_CONTINUE_SEARCH) {
		return true;
	}
	return false;
}

bool CheckOwnership()
{
	Queue queue;
	Owner owner;
	Upload cpp{1, Fault::Cpp};
	Upload seh{2, Fault::Structured};
	Upload success{3};
	Upload oversized{4};
	bool ok = true;
	const auto check = [&](bool valid, const char *label) {
		if (!valid) { std::printf("FAIL %s\n", label); ok = false; }
	};
	bool caught = false;
	try {
		queue.PushRetainingOwner(std::move(cpp), owner);
	} catch (const std::runtime_error &) {
		caught = true;
	}
	check(caught && owner.references == 0 && !queue.HasPending(), "C++ unwind releases the private owner reference");
	owner.references = 0;
	caught = PushOwnedWithStructuredFault(queue, seh, owner);
	check(caught && owner.references == 0 && !queue.HasPending(), "SEH unwind releases the private owner reference");
	owner.references = 0;

	check(queue.PushRetainingOwner(std::move(success), owner) && owner.references == 1u, "a queued upload retains exactly one private reference");
	auto pinned = queue.Take();
	queue.Retry(pinned);
	check(!queue.PushRetainingOwner(std::move(oversized), owner, mc::gfx::kMidFrameUploadBytes) && owner.references == 1u,
		  "budget rejection releases only the rejected upload reference");
	pinned = queue.Take();
	check(pinned.size() == 1 && pinned.front().value == 3, "retry preserves the accepted upload");
	owner.ReleasePrivate();
	queue.Recycle(pinned, true);
	check(owner.references == 0u && !queue.HasPending(), "drain releases the accepted reference once");
	return ok;
}
bool Check(Fault fault, bool retry)
{
	Queue queue;
	if (retry) {
		queue.Push(Upload{2});
		auto pinned = queue.Take();
		queue.Retry(pinned);
	}
	Upload upload{3, fault};
	bool caught = false;
	const size_t bytes = mc::gfx::kMidFrameUploadBytes - sizeof(Upload);
	if (fault == Fault::Structured) {
		caught = PushWithStructuredFault(queue, upload, bytes);
	} else {
		try {
			queue.Push(std::move(upload), bytes);
		} catch (const std::runtime_error &) {
			caught = true;
		}
	}
	const char *kind = fault == Fault::Structured ? "SEH" : "C++";
	if (!caught || !LockReleased(queue)) {
		printf("FAIL %s fault retry=%d: caught=%d or producer lock retained\n", kind, retry, caught);
		return false;
	}
	if (queue.HasPending() != retry || !queue.Push(Upload{7}, retry ? bytes : 1u)) {
		printf("FAIL %s fault retry=%d: invalid pending flag or byte budget charged\n", kind, retry);
		return false;
	}
	if (retry && (queue.Push(Upload{9}, 1u) || !LockReleased(queue))) {
		printf("FAIL %s retry: budget rejection did not release the lock\n", kind);
		return false;
	}
	auto first = queue.Take();
	if (!retry) return first.size() == 1 && first.front().value == 7 && !queue.HasPending();
	if (first.size() != 1 || first.front().value != 2 || !queue.HasPending()) return false;
	queue.Recycle(first, true);
	auto second = queue.Take();
	return second.size() == 1 && second.front().value == 7 && !queue.HasPending();
}
}

int main()
{
	bool ok = CheckOwnership();
	for (Fault fault : {Fault::Cpp, Fault::Structured}) {
		for (bool retry : {false, true}) {
			ok = Check(fault, retry) && ok;
		}
	}
	if (ok) puts("Async upload queue: owner references, lock, retry order and budget preserved across C++ and SEH unwind");
	return ok ? 0 : 1;
}
