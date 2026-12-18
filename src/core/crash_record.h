// Copyright (c) 2026 Softik Inquisitor (https://t.me/softik_inquisitor). SPDX-License-Identifier: CC-BY-NC-SA-4.0 (see LICENSE).
#pragma once

#include <string_view>

namespace mc {

constexpr bool IsPriorBootDiagnostic(std::string_view tag)
{
	return tag == "[AUTO-BOOT-FAIL]" || tag == "[AUTO-BOOT-L1]";
}

struct CrashRecord {
	std::string_view title;
	std::string_view trace;
	bool ownsPending = false;
};

inline CrashRecord SelectCrashRecord(std::string_view summary, std::string_view pending, std::string_view log)
{
	constexpr std::string_view prefix = "[AUTO-CRASH] ";
	if (summary.starts_with("[AUTO-HANG] ")) return {summary, log};
	const auto marker = pending.substr(0, pending.find_first_of("\r\n"));
	if (summary.empty()) summary = marker;
	if (!summary.starts_with(prefix) || summary.size() <= prefix.size() || summary.size() >= 256)
		return {};

	// Legacy pending files held only a title. A later boot may have replaced the log with another crash.
	const auto signature = summary.substr(prefix.size());
	const size_t last = log.rfind("Code=0x");
	if (last != log.npos && log.substr(last).starts_with(signature) &&
	    log.substr(last + signature.size()).starts_with(" TID="))
		return {summary, log, marker == summary};
	if (marker == summary && pending.size() > marker.size()) {
		const size_t body = pending.find_first_not_of("\r\n", marker.size());
		if (body != pending.npos && pending.find(signature, body) != pending.npos)
			return {summary, pending.substr(body), true};
	}
	return {summary, summary, marker == summary};
}

} // namespace mc
