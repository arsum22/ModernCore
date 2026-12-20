// Copyright (c) 2026 Softik Inquisitor (https://t.me/softik_inquisitor). SPDX-License-Identifier: CC-BY-NC-SA-4.0 (see LICENSE).
#pragma once

#include <windows.h>
#include <cstdint>
#include <vector>

namespace mc::gfx {

// Static uploads often get edited again while streaming. Keep their existing storage, never a resource
// reference. A ticket expires on eviction, even if a different buffer immediately reuses the same slot.
class RecentBufferUploads {
public:
	static constexpr size_t kBudget = 16u * 1024u * 1024u;
	static constexpr size_t kSlots = 256u;

	RecentBufferUploads()
	{
		for (unsigned i = 0; i < kSlots; ++i) m_slots[i].next = i + 1;
	}

	uint64_t Store(std::vector<uint8_t> &data)
	{
		const size_t bytes = data.capacity();
		if (data.empty() || bytes > kBudget) return 0;
		AcquireSRWLockExclusive(&m_lock);
		while (m_oldest < kSlots && (m_free >= kSlots || m_bytes + bytes > kBudget)) {
			if (!Remove(m_slots[m_oldest].ticket, nullptr)) break;
		}
		const unsigned id = m_free;
		if (id >= kSlots || m_bytes + bytes > kBudget) {
			ReleaseSRWLockExclusive(&m_lock);
			return 0;
		}
		auto &slot = m_slots[id];
		m_free = slot.next;
		slot.prev = m_newest;
		slot.next = kSlots;
		if (m_newest == kSlots) m_oldest = id;
		else m_slots[m_newest].next = id;
		m_newest = id;
		const uint64_t ticket = m_generation++ * kSlots + id;
		slot.ticket = ticket;
		slot.data.swap(data);
		m_bytes += bytes;
		ReleaseSRWLockExclusive(&m_lock);
		return ticket;
	}

	bool Take(uint64_t &ticket, std::vector<uint8_t> *out)
	{
		if (!ticket) return false;
		AcquireSRWLockExclusive(&m_lock);
		const bool found = Remove(ticket, out);
		ReleaseSRWLockExclusive(&m_lock);
		ticket = 0;
		return found;
	}

	void Trim()
	{
		AcquireSRWLockExclusive(&m_lock);
		while (m_oldest != kSlots) Remove(m_slots[m_oldest].ticket, nullptr);
		ReleaseSRWLockExclusive(&m_lock);
	}

private:
	struct Entry {
		std::vector<uint8_t> data;
		uint64_t ticket = 0;
		unsigned prev = kSlots, next = kSlots;
	};
	// [SimThread/Worker] Leaf lock. Only live tickets count toward the eviction order.
	SRWLOCK m_lock = SRWLOCK_INIT;
	Entry m_slots[kSlots]{};
	size_t m_bytes = 0;
	uint64_t m_generation = 1;
	unsigned m_free = 0, m_oldest = kSlots, m_newest = kSlots;

	bool Remove(uint64_t ticket, std::vector<uint8_t> *out)
	{
		const unsigned id = static_cast<unsigned>(ticket % kSlots);
		auto &slot = m_slots[id];
		if (slot.ticket != ticket) return false;
		if (slot.prev == kSlots) m_oldest = slot.next;
		else m_slots[slot.prev].next = slot.next;
		if (slot.next == kSlots) m_newest = slot.prev;
		else m_slots[slot.next].prev = slot.prev;
		slot.next = m_free;
		m_free = id;
		m_bytes -= slot.data.capacity();
		slot.ticket = 0;
		if (out) out->swap(slot.data);
		std::vector<uint8_t>().swap(slot.data);
		return true;
	}
};

} // namespace mc::gfx
