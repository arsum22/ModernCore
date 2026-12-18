// Copyright (c) 2026 Softik Inquisitor (https://t.me/softik_inquisitor). SPDX-License-Identifier: CC-BY-NC-SA-4.0 (see LICENSE).
#pragma once

#include <Windows.h>
#include <atomic>
#include <utility>
#include <vector>

namespace mc::gfx {

template<class Op>
class AsyncUploadQueue {
public:
	bool HasPending() const { return m_hasPending.load(std::memory_order_relaxed); }

	void Push(Op &&op)
	{
		AcquireSRWLockExclusive(&m_lock);
		m_pending.push_back(std::move(op));
		m_hasPending.store(true, std::memory_order_release);
		ReleaseSRWLockExclusive(&m_lock);
	}

	std::vector<Op> Take()
	{
		std::vector<Op> batch;
		AcquireSRWLockExclusive(&m_lock);
		if (!m_pending.empty()) {
			batch.swap(m_pending);
			m_pending.swap(m_spare);
			m_hasPending.store(false, std::memory_order_release);
		}
		ReleaseSRWLockExclusive(&m_lock);
		return batch;
	}

	void Recycle(std::vector<Op> &batch)
	{
		// Destroy payloads outside the producer lock, and keep storage for the next handoff.
		batch.clear();
		AcquireSRWLockExclusive(&m_lock);
		if (batch.capacity() > m_spare.capacity()) batch.swap(m_spare);
		ReleaseSRWLockExclusive(&m_lock);
	}

private:
	SRWLOCK m_lock = SRWLOCK_INIT; // Leaf lock, shared by upload producers and batch consumers.
	std::atomic<bool> m_hasPending{false}; // [Atomic: Producer->Consumer]
	std::vector<Op> m_pending; // [Producer/Consumer: m_lock]
	std::vector<Op> m_spare; // [Consumer: m_lock]
};

} // namespace mc::gfx
