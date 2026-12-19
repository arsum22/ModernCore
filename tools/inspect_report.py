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
        top = sorted(rows, key=lambda r: r["work_us"], reverse=True)[:5]
        skin_fields = ("skin_accepted", "skin_native", "skin_empty", "alpha_zero", "no_indices",
                       "geometry_fallback", "pose_fallback", "texture_fallback", "offscreen_native")
        result = dict(meta, status="ok", slowest=[{k: r[k] for k in fields} for r in top],
                      no_render_observation=sum(not (r["direct"] or r["replay"] or r["cl_reuse"]) for r in rows),
                      failed_skin_items=sum(r["skin_failed_items"] for r in rows),
                      rejected_skin_instances=sum(r["skin_rejected"] for r in rows),
                      over_budget=sum(r["work_us"] * r["target_hz"] > 1_000_000 for r in rows))
        if rows:
            result["skin_counts"] = {k: sum(r[k] for r in rows) for k in skin_fields if k in rows[0]}
        if at is not None:
            target = at * 1_000_000
            context = fields + skin_fields + ("empty_verts", "empty_bones", "rigid", "pass", "hud_spans")
            result["within_50ms"] = [{k: r[k] for k in context if k in r}
                                     for r in rows if abs(r["elapsed_us"] - target) <= 50_000]
        return result
    except (KeyError, ValueError, csv.Error):
        return {"status": "invalid"}


def summarize(text, archive=None, at=None):
    starts = list(re.finditer(r"^ModernCore [^\n]*Forensic Debug Session \(", text, re.M))
    report = text[starts[-1].start():] if starts else text
    result = {"build": identity(report, archive), "trace": trace_summary(report, at)}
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
