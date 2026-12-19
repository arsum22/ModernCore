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

	uint64_t Store(std::vector<uint8_t> &data)
	{
		const size_t bytes = data.capacity();
		if (data.empty() || bytes > kBudget) return 0;
		AcquireSRWLockExclusive(&m_lock);
		while (m_next - m_oldest >= kSlots || m_bytes + bytes > kBudget)
			Remove(m_oldest++, nullptr);
		const uint64_t ticket = m_next++;
		auto &slot = m_slots[ticket % kSlots];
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
		while (m_oldest < m_next) Remove(m_oldest++, nullptr);
		ReleaseSRWLockExclusive(&m_lock);
	}

private:
	struct Entry {
		std::vector<uint8_t> data;
		uint64_t ticket = 0;
	};
	// [SimThread/Worker] Leaf lock. Never call the device or the presenter while holding it.
	SRWLOCK m_lock = SRWLOCK_INIT;
	Entry m_slots[kSlots]{};
	size_t m_bytes = 0;
	uint64_t m_oldest = 1, m_next = 1;

	bool Remove(uint64_t ticket, std::vector<uint8_t> *out)
	{
		auto &slot = m_slots[ticket % kSlots];
		if (slot.ticket != ticket) return false;
		m_bytes -= slot.data.capacity();
		slot.ticket = 0;
		if (out) out->swap(slot.data);
		std::vector<uint8_t>().swap(slot.data);
		return true;
	}
};

} // namespace mc::gfx
