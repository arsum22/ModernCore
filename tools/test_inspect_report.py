# Copyright (c) 2026 Softik Inquisitor. SPDX-License-Identifier: CC-BY-NC-SA-4.0
import unittest
from unittest.mock import patch

import inspect_report as report


class InspectTests(unittest.TestCase):
    def test_last_capture_only(self):
        first = "ModernCore x Forensic Debug Session (30s)\n[MC_BUILD commit=" + "a"*40 + " state=clean channel=ci]\n"
        second = first.replace("clean", "modified") + "User Note: private\n"
        with patch.object(report, "git", side_effect=AssertionError):
            result = report.summarize(first + second)
        self.assertEqual(result["build"]["relation"], "unknown")
        self.assertEqual(result["build"]["state"], "modified")
        self.assertNotIn("private", str(result))

    def test_ambiguous_pe(self):
        with patch.object(report, "archived_builds", return_value=["abcdef1", "1234567"]):
            result = report.identity("ModernCore.asi PE=12345678_12345678", True)
        self.assertEqual(result["relation"], "unknown")
        self.assertNotIn("commit", result)

    def test_metrics(self):
        text = ("[MC_LATENCY stream=render n=1001 p99Us=12345 low1=81.00 private=4321]\n"
                "[MC_TIMING_V1 units=ms]\n"
                "[MC_SIM class=over ticks=123 valid=120 gameMs=11.1 sceneMs=4.0]\n"
                "  op=sync calls=7 totalUs=12000 worstTickUs=5100 frame=4 seq=5\n"
                "  op=private calls=1\n[/MC_TIMING_V1]\n"
                "[MC_CPU sampler=ok samples=322 failed=0]\n[MC_INCIDENT frame=180 seq=7 syncUs=73000 private=6410]\n")
        parsed = report.summarize(text)["diagnostics"]
        self.assertEqual(parsed["render"]["low1"], 81.0)
        self.assertEqual(parsed["sim_groups"]["over"]["operations"]["sync"]["worstTickUs"], 5100)
        self.assertEqual(parsed["cpu"]["sampler"], "ok")
        self.assertEqual(parsed["incidents"], [{"frame": 180, "seq": 7, "syncUs": 73000}])
        self.assertNotIn("private", str(parsed))
        self.assertNotIn("sim_groups", report.summarize(text.split("[/MC_TIMING_V1]")[0])["diagnostics"])

    def test_trace(self):
        header = "[MC_TRACE_V1 total=3 kept=1 omitted=2 unmatchedExec=0]\n"
        columns = ("elapsed_us,frame,seq,work_us,game_us,scene_us,scene_valid,slot_us,readback_us,target_hz,"
                   "skin_items,skin_failed_items,skin_submitted,skin_culled,skin_rejected,direct,prep,replay,cl_reuse\n")
        line = "78260,44,53,17450,9450,8000,1,0,0,100,300,2,290,8,0,1,0,0,1\n"
        data = header + columns + line
        self.assertEqual(report.trace_summary(data)["status"], "incomplete")
        parsed = report.trace_summary(data + "[/MC_TRACE_V1]")
        detail = ("\n[MC_ACTIVITY_V1 kept=1 omitted=2 times=us]\n"
                  "frame,seq,world,sync,hud,private\n44,53,2500,9900,200,8900\n[/MC_ACTIVITY_V1]\n")
        joined = report.trace_summary(data + "[/MC_TRACE_V1]" + detail, 0.078)
        self.assertEqual(joined["slowest"][0]["activity"]["sync"], 9900)
        self.assertNotIn("private", str(joined))
        self.assertEqual(joined["within_50ms"][0]["activity"]["world"], 2500)
        for broken in (detail.replace("44,53,", "44,51,"), detail[:-5], detail.replace("9900", "oops")):
            bad = report.trace_summary(data + "[/MC_TRACE_V1]" + broken)
            self.assertNotIn("activity", bad["slowest"][0])
        self.assertEqual(parsed["failed_skin_items"], 2)
        self.assertEqual(parsed["over_budget"], 1)
        self.assertEqual(parsed["slowest"][0]["seq"], 53)
        self.assertEqual(parsed["no_render_observation"], 0)
        self.assertEqual(report.trace_summary(data + "[/MC_TRACE_V1]", 0.078)["within_50ms"][0]["frame"], 44)
        self.assertEqual(report.trace_summary(data + "[/MC_TRACE_V1]", 1.078)["within_50ms"], [])
        self.assertEqual(report.trace_summary(header + columns + "[/MC_TRACE_V1]")["status"], "incomplete")


if __name__ == "__main__":
    unittest.main()
