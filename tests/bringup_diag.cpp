// Copyright (c) 2026 Softik Inquisitor. SPDX-License-Identifier: CC-BY-NC-SA-4.0 (see LICENSE).
#include <cstdio>
#include <cstring>
#include <barrier>
#include <new>
#include <thread>
#include "gfx/bringup_diag.h"

using mc::gfx::BringupStage;
using mc::gfx::BringupStageName;
using mc::gfx::ClassifyCreateDevicePassthrough;
using mc::gfx::CreateDevicePassthrough;
using mc::gfx::CreateDevicePassthroughLog;
using mc::gfx::CreateDevicePassthroughReason;

static int failures;
static void Check(bool value, const char *message)
{
	if (!value) { ++failures; std::printf("FAIL %s\n", message); }
}

static bool ConcurrentCreateDeviceLogging()
{
	constexpr unsigned rounds = 4096;
	CreateDevicePassthroughLog log;
	std::barrier rendezvous{3};
	unsigned remote[2]{};
	auto run = [&](unsigned index) {
		for (unsigned i = 0; i < rounds; ++i) {
			rendezvous.arrive_and_wait();
			remote[index] += log.ShouldLog(CreateDevicePassthrough::kNotGameWindow);
			rendezvous.arrive_and_wait();
		}
	};
	std::thread first(run, 0u), second(run, 1u);
	unsigned duplicates = 0;
	for (unsigned i = 0; i < rounds; ++i) {
		// Keep resetting out of both active CreateDevice calls.
		log.~CreateDevicePassthroughLog();
		new (&log) CreateDevicePassthroughLog{};
		const unsigned before = remote[0] + remote[1];
		rendezvous.arrive_and_wait();
		rendezvous.arrive_and_wait();
		duplicates += remote[0] + remote[1] - before != 1u;
	}
	first.join();
	second.join();
	std::printf("Concurrent passthrough reason duplicates=%u\n", duplicates);
	return duplicates == 0;
}

int main()
{
	Check(ConcurrentCreateDeviceLogging(), "the same reason is claimed once across concurrent device creation");
	// Order matters: a probe window never takes the device slot, so it must win over the slot verdict.
	Check(ClassifyCreateDevicePassthrough(false, false, true) == CreateDevicePassthrough::kNotGameWindow,
	      "a probe window is reported before the slot");
	Check(ClassifyCreateDevicePassthrough(false, true, true) == CreateDevicePassthrough::kNotGameWindow,
	      "a probe window is reported before the degrade level");
	Check(ClassifyCreateDevicePassthrough(true, true, true) == CreateDevicePassthrough::kPassiveSafe,
	      "the passive-safe level is reported before the slot");
	Check(ClassifyCreateDevicePassthrough(true, false, true) == CreateDevicePassthrough::kSlotBusy,
	      "a taken slot is reported as such");
	Check(ClassifyCreateDevicePassthrough(true, false, false) == CreateDevicePassthrough::kNone,
	      "a real game window with a free slot is ours");

	// The call site only exchanges the slot when the first two checks pass; the classifier must not
	// invent a passthrough when the slot was never taken.
	Check(ClassifyCreateDevicePassthrough(true, false, false) == CreateDevicePassthrough::kNone,
	      "no slot, no passthrough");

	Check(std::strcmp(CreateDevicePassthroughReason(CreateDevicePassthrough::kNone), "no passthrough") == 0,
	      "the no-passthrough reason is spelled out");

	// Every reason must be printable and distinct: a log that names two different causes with the same
	// words is as useless as the bare "native D3D9 fallback" line this replaces.
	{
		const CreateDevicePassthrough all[] = {
			CreateDevicePassthrough::kNone, CreateDevicePassthrough::kNotGameWindow,
			CreateDevicePassthrough::kPassiveSafe, CreateDevicePassthrough::kSlotBusy,
		};
		for (const CreateDevicePassthrough a : all) {
			const char *na = CreateDevicePassthroughReason(a);
			Check(na && na[0], "every passthrough reason has text");
			for (const CreateDevicePassthrough b : all) {
				if (a >= b) continue;
				const char *nb = CreateDevicePassthroughReason(b);
				Check(nb && std::strcmp(na, nb) != 0, "passthrough reasons are distinct");
			}
		}
	}

	// One line per distinct reason per process, so a probe-device loop cannot flood the log.
	{
		CreateDevicePassthroughLog log;
		Check(!log.ShouldLog(CreateDevicePassthrough::kNone), "no passthrough, no line");
		Check(log.ShouldLog(CreateDevicePassthrough::kSlotBusy), "the first occurrence is logged");
		Check(!log.ShouldLog(CreateDevicePassthrough::kSlotBusy), "a repeat of the same reason is not");
		Check(log.ShouldLog(CreateDevicePassthrough::kPassiveSafe), "a different reason is still logged");
		Check(log.ShouldLog(CreateDevicePassthrough::kNotGameWindow), "a third reason is still logged");
	}

	// Stage names: every stage has text, all of them differ, and a fresh presenter reports kNone.
	{
		const BringupStage stages[] = {
			BringupStage::kNone, BringupStage::kFactory, BringupStage::kDevice, BringupStage::kExecutor,
			BringupStage::kSwapChain, BringupStage::kEvents, BringupStage::kMainTarget, BringupStage::kComplete,
		};
		Check(std::strcmp(BringupStageName(BringupStage::kNone), "not started") == 0,
		      "an untouched presenter reports no stage");
		for (const BringupStage a : stages) {
			const char *na = BringupStageName(a);
			Check(na && na[0], "every stage has a name");
			for (const BringupStage b : stages) {
				if (a >= b) continue;
				Check(std::strcmp(na, BringupStageName(b)) != 0, "stage names are distinct");
			}
		}
	}

	// The enum values are used as bits/ordinal markers elsewhere: keep them stable and ordered so a
	// reorder cannot silently relabel an existing log line.
	Check(static_cast<uint8_t>(BringupStage::kFactory) < static_cast<uint8_t>(BringupStage::kDevice), "stage order");
	Check(static_cast<uint8_t>(BringupStage::kDevice) < static_cast<uint8_t>(BringupStage::kExecutor), "stage order");
	Check(static_cast<uint8_t>(BringupStage::kExecutor) < static_cast<uint8_t>(BringupStage::kSwapChain), "stage order");
	Check(static_cast<uint8_t>(BringupStage::kSwapChain) < static_cast<uint8_t>(BringupStage::kEvents), "stage order");
	Check(static_cast<uint8_t>(BringupStage::kEvents) < static_cast<uint8_t>(BringupStage::kMainTarget), "stage order");
	Check(static_cast<uint8_t>(BringupStage::kMainTarget) < static_cast<uint8_t>(BringupStage::kComplete), "stage order");

	if (!failures) std::puts("Bring-up diagnostics: PASS");
	return failures ? 1 : 0;
}
