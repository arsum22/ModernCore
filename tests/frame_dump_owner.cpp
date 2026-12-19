// Copyright (c) 2026 Softik Inquisitor (https://t.me/softik_inquisitor). SPDX-License-Identifier: CC-BY-NC-SA-4.0 (see LICENSE).
#pragma comment(lib, "build/obj/moderncore_test.lib")
#pragma comment(lib, "delayimp.lib")
#pragma comment(lib, "user32.lib")
#pragma comment(lib, "gdi32.lib")
#pragma comment(lib, "kernel32.lib")
#pragma comment(lib, "advapi32.lib")
#pragma comment(lib, "shell32.lib")
#pragma comment(lib, "psapi.lib")
#pragma comment(lib, "winmm.lib")
#pragma comment(lib, "dxgi.lib")
#pragma comment(lib, "d3d11.lib")
#pragma comment(lib, "dxguid.lib")
#pragma comment(lib, "d3dcompiler.lib")
#include "core/config.cpp"
#include "core/debug_session.cpp"
#include <fstream>
#include <iterator>

namespace {
HANDLE finished;
std::string attached;
int failures;

void Check(bool ok, const char *what)
{
	if (!ok) { ++failures; printf("FAIL %s\n", what); }
}

bool EndSession()
{
	mc::DebugSessionStopNow();
	if (WaitForSingleObject(finished, 5000) != WAIT_OBJECT_0) return false;
	const ULONGLONG start = GetTickCount64();
	while (mc::g_finalizing.load(std::memory_order_acquire)) {
		if (GetTickCount64() - start > 5000) return false;
		Sleep(1);
	}
	return ResetEvent(finished) != 0;
}

void Capture(uint32_t seq, const char *text)
{
	mc::DebugDumpOnSimFrameStart(seq, seq, false, true, false, 640, 480);
	mc::DebugDumpLine("%s", text);
	mc::DebugDumpOnSimFrameEnd(seq);
	Check(mc::DebugDumpBeginRenderExec(seq, false), "owner frame record missing");
	mc::DebugDumpEndRenderExec();
}
}

namespace mc {

void IssueReportRecordGpuInfo(ID3D11Device *) {}
void IssueReportRecordFrameTiming(const HitchFrameSample &, bool) {}
void IssueReportNotifyDeviceReset() {}
void IssueReportSubmitAsync(const char *) {}
void IssueReportPollChatStatus() {}
void IssueReportNotifyCrashImmediate(const char *) {}
void IssueReportUploadPendingCrashAsync() {}
void IssueReportNotifyBootOrDegradeAsync(const char *, const char *) {}
void IssueReportSubmitWithDumpAsync(const char *, const char *path, bool silent)
{
	attached.clear();
	if (path) {
		std::ifstream file(path, std::ios::binary);
		attached.assign(std::istreambuf_iterator<char>(file), std::istreambuf_iterator<char>());
		file.close();
		if (silent) DeleteFileA(path);
	}
	SetEvent(finished);
}
}

int main()
{
	using namespace mc;
	char tmp[MAX_PATH]{}, dir[MAX_PATH]{};
	if (!GetTempPathA(MAX_PATH, tmp) || !GetTempFileNameA(tmp, "mcd", 0, dir) ||
	    !DeleteFileA(dir) || !CreateDirectoryA(dir, nullptr) || !SetEnvironmentVariableA("TMP", dir)) return 2;
	const std::string base = std::string(dir) + "\\";
	const std::string stale = base + "ModernCore_dump.tmp";
	std::ofstream(stale) << "STALE_CAPTURE_FROM_ANOTHER_PROCESS";
	strcpy_s(g_logPath, (base + "ModernCore.log").c_str());
	finished = CreateEventA(nullptr, TRUE, FALSE, nullptr);
	if (!finished) return 2;

	DebugSessionStart(3, "auto", true);
	if (!EndSession()) return 3;
	Check(attached.find("STALE_CAPTURE_FROM_ANOTHER_PROCESS") == std::string::npos, "silent session attached stale capture");
	Check(GetFileAttributesA(stale.c_str()) != INVALID_FILE_ATTRIBUTES, "silent session deleted foreign capture");
	DebugSessionStart(3, "manual", false);
	Capture(9, "OWNED_CAPTURE");
	RequestFrameDump();
	DebugDumpOnSimFrameStart(10, 10, false, true, false, 640, 480);
	DebugDumpLine("UNRELATED_CAPTURE");
	DebugDumpOnSimFrameEnd(10);
	if (DebugDumpBeginRenderExec(10, false)) DebugDumpEndRenderExec();
	if (!EndSession()) return 3;
	Check(attached.find("OWNED_CAPTURE") != std::string::npos, "manual session lost its capture");
	Check(attached.find("UNRELATED_CAPTURE") == std::string::npos, "manual session uploaded another capture");

	DeleteFileA(g_logPath);
	DebugSessionStart(3, "stop-before-frame", false);
	if (!EndSession()) return 3;
	DebugSessionStart(3, "after-stop", false);
	Capture(11, "NEXT_SESSION_CAPTURE");
	if (!EndSession()) return 3;
	Check(attached.find("NEXT_SESSION_CAPTURE") != std::string::npos, "abandoned ticket blocked the next session");

	CloseHandle(finished);
	DeleteFileA(stale.c_str());
	DeleteFileA(g_logPath);
	RemoveDirectoryA(dir);
	printf("frame_dump_owner failures=%d\n", failures);
	return failures != 0;
}
