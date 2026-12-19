# Copyright (c) 2026 Softik Inquisitor. SPDX-License-Identifier: CC-BY-NC-SA-4.0
"""Summarize the last ModernCore session as JSON without printing notes, paths or player data.

python tools/inspect_report.py ModernCore.log [--archive DIRECTORY]
An optional legacy archive contains nightly-<revision>/Nightly.asi and matching
verified-<revision>.txt files with "<revision> <SHA256> <size>". PE matches are
candidates only. No executable is loaded and no network access is needed.
"""

import argparse
import csv
import hashlib
import json
import math
import re
import statistics
import struct
import subprocess
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]


def git(*args):
    result = subprocess.run(["git", "-C", str(ROOT), *args], capture_output=True, text=True)
    return result.stdout.strip() if result.returncode == 0 else None


def archived_builds(archive, pe):
    for file in archive.glob("nightly-*/Nightly.asi"):
        rev = file.parent.name[8:]
        if not re.fullmatch("[0-9a-f]{7,40}", rev):
            continue
        try:
            manifest = (archive / f"verified-{rev}.txt").read_text(encoding="utf-8-sig").split()
            data = file.read_bytes()
            if manifest != [rev, hashlib.sha256(data).hexdigest(), str(len(data))]:
                continue
            offset = struct.unpack_from("<I", data, 60)[0]
            if data[:2] != b"MZ" or data[offset:offset+4] != b"PE\0\0":
                continue
            stamp = struct.unpack_from("<I", data, offset + 8)[0]
            size = struct.unpack_from("<I", data, offset + 80)[0]
            if f"{stamp:08X}_{size:08X}" == pe:
                yield rev
        except (OSError, UnicodeError, struct.error):
            continue


def identity(report, archive):
    result = {"source": "unknown", "relation": "unknown"}
    match = re.search(r"^\[MC_BUILD commit=([0-9a-f]{40}|unknown) state=(clean|modified|unknown) "
                      r"channel=(ci|local|unknown)\]$", report, re.M)
    if match:
        rev, state, channel = match.groups()
        result.update(source="embedded", commit=rev, state=state, channel=channel)
        if state != "clean" or rev == "unknown":
            return result
    else:
        ids = set(re.findall(r"ModernCore[^|\n]*?\bPE=([0-9A-F]{8}_[0-9A-F]{8})\b", report))
        if len(ids) != 1:
            return result
        result["pe"] = ids.pop()
        if not archive:
            return result
        candidates = sorted(archived_builds(archive, result["pe"]))
        result["candidates"] = candidates
        if len(candidates) != 1:
            return result
        rev = candidates[0]
        result["source"] = "pe_candidate"
    try:
        sha = git("rev-parse", "--verify", rev + "^{commit}")
        head = git("rev-parse", "--verify", "HEAD")
        if sha and head:
            result.update(commit=sha, compared_to=head)
            if sha == head:
                result["relation"] = "same"
            elif git("merge-base", "--is-ancestor", sha, head) is not None:
                result["relation"] = "older"
                result["behind"] = int(git("rev-list", "--count", sha + ".." + head))
                result["newer_src_commits"] = git("log", "-20", "--format=%h", sha + ".." + head, "--", "src").split()
    except (OSError, ValueError, TypeError):
        pass
    return result


def activity(report, ticks):
    """Join a complete suffix on both IDs. Preserve the older trace if any row is incomplete."""
    match = re.search(r"^\[MC_ACTIVITY_V1 kept=(\d{1,10}) omitted=(\d{1,10}) times=us\]\n", report, re.M)
    if not match:
        return {"status": "absent"}
    body, end, _ = report[match.end():].partition("[/MC_ACTIVITY_V1]")
    n = int(match[1])
    if not end or n > len(ticks):
        return {"status": "incomplete"}
    allowed = ("world", "pre_render", "hud", "subtick", "sync", "submit", "main_pause", "game_event", "pads",
               "shader_hit", "shader_miss", "vb", "ib", "failed", "before_copy", "vehicle_step_mm", "cut_mask",
               "move_x", "move_y", "input_mask", "shader_key", "shader_max", "cf_mode", "cf_r", "cf_g", "cf_b")
    try:
        parsed = []
        for row in csv.DictReader(body.splitlines()):
            if len(parsed) >= n or None in row or any(not re.fullmatch(r"-?\d{1,20}", v or "") for v in row.values()):
                return {"status": "invalid"}
            tick = ticks[len(ticks) - n + len(parsed)]
            if (int(row["frame"]), int(row["seq"])) != (tick["frame"], tick["seq"]):
                return {"status": "mismatch"}
            parsed.append({key: int(row[key]) for key in allowed if key in row})
        if len(parsed) != n:
            return {"status": "incomplete"}
        for tick, row in zip(ticks[len(ticks)-n:], parsed):
            tick["activity"] = row
        return {"status": "ok", "kept": n, "omitted": int(match[2])}
    except (KeyError, ValueError, csv.Error):
        return {"status": "invalid"}


def diagnostics(report):
    def numbers(line, names):
        pairs = re.findall(r"\b(\w+)=(-?\d{1,20}(?:\.\d{1,8})?)(?=[ \]]|$)", line)
        return {k: float(v) if "." in v else int(v) for k, v in pairs if k in names.split()}

    result = {}
    for stream, line in re.findall(r"^\[MC_LATENCY stream=(render|sim) (.*)\]$", report, re.M):
        result[stream] = numbers(line, "n skipped p50Us p95Us p99Us p999Us maxUs low1 low01 stalls50 stallUs totalUs")
    cpu = re.search(r"^\[MC_CPU sampler=(ok|off|idle|empty|busy|open_failed|create_failed) (.*)\]$", report, re.M)
    if cpu:
        result["cpu"] = dict(numbers(cpu[2], "samples idle failed capped sampleWallMs maxSampleMs"), sampler=cpu[1])
    for key, names in (("PRESENT", "focused gpuPaceMs peakGpuPaceMs peakFrame"),
                       ("MEMORY", "n privateStartMB privateEndMB privatePeakMB wsPeakMB freeVaMinMB pageFaults"),
                       ("GPU", "samples invalid saturated")):
        row = re.search(r"^\[MC_" + key + r" (.*)\]$", report, re.M)
        if row:
            result[key.lower()] = numbers(row[1], names)
    if "gpu" in result:
        for name, line in re.findall(r"^  pass=(retained|skin|custom|ffp|offscreen) (.*)$", report, re.M):
            result["gpu"][name] = numbers(line, "meanMs peakMs peakSeq")
    incident_fields = ("frame seq syncUs submitUs pauseUs worldUs preUs hudUs subUs eventUs padsUs shaderKey "
                       "shaderMaxUs hitUs missUs vb ib failed skin bones empty pass target")
    result["incidents"] = [numbers(line, incident_fields)
                           for line in re.findall(r"^\[MC_INCIDENT (.*)\]$", report, re.M)[:10]]
    _, start, tail = report.partition("[MC_TIMING_V1 ")
    body, end, _ = tail.partition("[/MC_TIMING_V1]")
    if start and end:
        groups = result["sim_groups"] = {}
        current = None
        for line in body.splitlines():
            if line.startswith("[MC_SIM "):
                current = None
                match = re.match(r"\[MC_SIM class=(within|over|uncapped|gap) ", line)
                if match:
                    current = groups[match[1]] = numbers(line, "ticks valid workMs gameMs sceneMs postMs budgetMs paceMs slotMs textureMs")
                continue
            if current is None:
                continue
            if line.startswith("  reads "):
                current["reads"] = numbers(line, "surface vb ib failed untimedMap totalMs beforeCopyMs mapMs")
            if line.startswith("  mean "):
                current["mean"] = numbers(line, "rigid skin bones pass im3d worldText")
            op = re.match(r"  op=(world|preRender|hud|subtick|sync|submit|mainPause|gameEvent|pads|shaderHit|shaderMiss) ", line)
            if op:
                current.setdefault("operations", {})[op[1]] = numbers(line, "calls totalUs worstTickUs frame seq meanUsPerTick")
    return result


def trace_summary(report, at=None):
    header = re.search(r"^\[MC_TRACE_V1 (.+?)\]\n", report, re.M)
    if not header:
        return {"status": "absent"}
    if header[1] == "error=allocation":
        return {"status": "allocation_failed"}
    body, end, _ = report[header.end():].partition("[/MC_TRACE_V1]")
    if not end:
        return {"status": "incomplete"}
    meta = {k: int(v) for k, v in re.findall(r"(total|kept|omitted|unmatchedExec)=(\d{1,10})\b", header[1])}
    try:
        rows = []
        reader = csv.DictReader(body.splitlines())
        for row in reader:
            if len(rows) >= 8192 or None in row or any(not re.fullmatch(r"-?\d{1,20}", v or "") for v in row.values()):
                return {"status": "invalid"}
            rows.append({k: int(v) for k, v in row.items()})
        if len(rows) != meta["kept"] or meta["total"] != len(rows) + meta["omitted"]:
            return {"status": "incomplete"}
        # Only numeric fields from a fixed allowlist may leave the parser.
        fields = ("elapsed_us", "frame", "seq", "work_us", "game_us", "scene_us", "scene_valid",
                  "slot_us", "readback_us", "target_hz", "skin_items", "skin_failed_items",
                  "skin_submitted", "skin_culled", "skin_rejected", "direct", "prep", "replay", "cl_reuse")
        if any(not all(k in r for k in fields) for r in rows):
            return {"status": "invalid"}
        activity_status = activity(report, rows)
        top = sorted(rows, key=lambda r: r["work_us"], reverse=True)[:5]
        skin_fields = ("skin_accepted", "skin_native", "skin_empty", "alpha_zero", "no_indices",
                       "geometry_fallback", "pose_fallback", "texture_fallback", "offscreen_native")
        result = dict(meta, status="ok", activity=activity_status,
                      slowest=[{k: r[k] for k in fields + ("activity",) if k in r} for r in top],
                      no_render_observation=sum(not (r["direct"] or r["replay"] or r["cl_reuse"]) for r in rows),
                      failed_skin_items=sum(r["skin_failed_items"] for r in rows),
                      rejected_skin_instances=sum(r["skin_rejected"] for r in rows),
                      over_budget=sum(r["work_us"] * r["target_hz"] > 1_000_000 for r in rows))
        if rows:
            result["skin_counts"] = {k: sum(r[k] for r in rows) for k in skin_fields if k in rows[0]}
        if at is not None:
            target = at * 1_000_000
            context = fields + skin_fields + ("empty_verts", "empty_bones", "rigid", "pass", "hud_spans", "activity")
            result["within_50ms"] = [{k: r[k] for k in context if k in r}
                                     for r in rows if abs(r["elapsed_us"] - target) <= 50_000]
        return result
    except (KeyError, ValueError, csv.Error):
        return {"status": "invalid"}


def summarize(text, archive=None, at=None):
    starts = list(re.finditer(r"^ModernCore [^\n]*Forensic Debug Session \(", text, re.M))
    report = text[starts[-1].start():] if starts else text
    result = {"build": identity(report, archive), "trace": trace_summary(report, at)}
    result["diagnostics"] = diagnostics(report)
    totals = re.search(r"^  Totals: (.+)$", report, re.M)
    if totals:
        result["totals"] = {key: float(value) for key, value in re.findall(
            r"\b(AvgSimHz|AvgFPS|AvgGpu|SimFrames|RepFrames|MinFreeVA)=([0-9]+(?:\.[0-9]+)?)", totals[1])}
    samples = []
    for line in report.splitlines():
        parts = line.split("|")
        if len(parts) == 8 and re.fullmatch(r"\s*\d+s\s*", parts[0]):
            try:
                hz = float(parts[2].split()[0])
                if math.isfinite(hz):
                    samples.append((int(parts[4].split()[0]), hz))
            except (IndexError, ValueError):
                continue
    if samples:
        # The count is a snapshot, whereas SimHz covers the preceding interval.
        result["rigid_snapshots"] = {}
        for label, group in (("under_200", [hz for rigid, hz in samples if rigid < 200]),
                             ("over_1500", [hz for rigid, hz in samples if rigid > 1500])):
            if group:
                result["rigid_snapshots"][label] = dict(n=len(group), median_hz=round(statistics.median(group), 2))
    return result


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("log", type=Path)
    parser.add_argument("--archive", type=Path)
    parser.add_argument("--at", type=float, help="show ticks within 50 ms of this second from capture start")
    args = parser.parse_args()
    print(json.dumps(summarize(args.log.read_text(encoding="utf-8", errors="replace"), args.archive, args.at),
                     indent=2, allow_nan=False))
