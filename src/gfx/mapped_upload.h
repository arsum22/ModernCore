// Copyright (c) 2026 Softik Inquisitor (https://t.me/softik_inquisitor). SPDX-License-Identifier: CC-BY-NC-SA-4.0.
#pragma once

#include <windows.h>
#include <stdint.h>
#include <string.h>

namespace mc::gfx {

inline int FilterMappedWriteFault(const EXCEPTION_POINTERS *ep, const void *dst, size_t rowBytes,
                                  uint32_t rows, size_t dstPitch)
{
	const auto *ex = ep->ExceptionRecord;
	if (ex->ExceptionCode != EXCEPTION_ACCESS_VIOLATION || ex->NumberParameters < 2 ||
	    ex->ExceptionInformation[0] != 1)
		return EXCEPTION_CONTINUE_SEARCH;

	// Only the driver's mapped destination is recoverable. Never absorb source faults or writes into padding.
	const uintptr_t base = reinterpret_cast<uintptr_t>(dst);
	const uintptr_t addr = ex->ExceptionInformation[1];
	if (addr < base) return EXCEPTION_CONTINUE_SEARCH;
	const uintptr_t off = addr - base;
	const bool inRow = rows == 1 ? off < rowBytes : off / dstPitch < rows && off % dstPitch < rowBytes;
	return inRow ? EXCEPTION_EXECUTE_HANDLER : EXCEPTION_CONTINUE_SEARCH;
}

inline bool TryWriteMappedUpload(void *dst, const void *src, size_t rowBytes, uint32_t rows = 1,
                                 size_t dstPitch = 0, size_t srcPitch = 0)
{
	if (!dst || !src || !rowBytes || !rows) return false;
	if (rows > 1 && (dstPitch < rowBytes || srcPitch < rowBytes)) return false;
	const uint64_t last = static_cast<uint64_t>(rows - 1u) * dstPitch + (rowBytes - 1u);
	if (last > UINTPTR_MAX - reinterpret_cast<uintptr_t>(dst)) return false;
	__try {
		if (rows == 1 || (rowBytes == dstPitch && rowBytes == srcPitch)) {
			memcpy(dst, src, rowBytes * rows);
		} else {
			for (uint32_t y = 0; y < rows; ++y)
				memcpy(static_cast<uint8_t *>(dst) + y * dstPitch,
				       static_cast<const uint8_t *>(src) + y * srcPitch, rowBytes);
		}
		return true;
	} __except (FilterMappedWriteFault(GetExceptionInformation(), dst, rowBytes, rows, dstPitch)) {
		return false;
	}
}

} // namespace mc::gfx
