// Copyright (c) 2026 Softik Inquisitor (https://t.me/softik_inquisitor). SPDX-License-Identifier: CC-BY-NC-SA-4.0 (see LICENSE).
#pragma once

#include <windows.h>

namespace mc::gfx {

inline int DecodeSampText(const char *text, int bytes, wchar_t *out, int capacity)
{
	for (int i = 0; (bytes < 0 || i < bytes) && text[i]; ++i) {
		if (static_cast<unsigned char>(text[i]) < 0x80u) continue;
		// Decide for the whole string. A legacy line can contain a valid UTF-8 subsequence.
		const int written = MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, text, bytes, out, capacity);
		if (written || GetLastError() != ERROR_NO_UNICODE_TRANSLATION) return written;
		break;
	}
	return MultiByteToWideChar(CP_ACP, 0, text, bytes, out, capacity);
}

} // namespace mc::gfx
