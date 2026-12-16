#!/usr/bin/env python3
"""One row of fixed fields from a player's console.log: build, machine, GPU, how far the boot got, frame times, error.

Why: a performance or bug report brings its console.log, and reading the machine and the frame times out of it by hand
does not scale past a few issues. Every log turns into the same row here, so a table of reports, a census of many logs
and a bot read one thing. From mkw-recomp's tools/github/logrow.py (MIT, same author), with twoxy's log: the head the
runtime writes (`[runtime] twoxy <commit>`, `OS:`, `CPU:`), Aurora's adapter lines (`Device:`, `Driver:`, `API:`) and
perf_stats.cpp's `frametime:` lines. The frame times are the `frametime: exit` line when the game closed normally;
otherwise the `frametime: 60 s` windows together (mean over all their frames, the lowest 1 % low of them).

Usage: python3 tools/runner/logrow.py LOG...           (one TSV row per log, with a header)
       python3 tools/runner/logrow.py --json LOG...    (one JSON object per line)
"""

from __future__ import annotations

import argparse
import json
import re
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
from logread import FATAL, MILESTONES

FIELDS = (
    "version", "os", "cpu", "threads", "ram_mib", "api", "gpu", "driver", "reached",
    "frames_from", "run_s", "fps_mean", "fps_low1", "over_25ms", "over_50ms", "over_100ms", "error",
)  # fmt: skip

VERSION = re.compile(r"\[runtime\] twoxy (\S+)")
OS = re.compile(r"\[runtime\] OS: (.+)")
CPU = re.compile(r"\[runtime\] CPU: (.+), (\d+) threads, RAM (\d+) MiB")
API = re.compile(r"^(?:\[\s*[\d.]+\] )?\s+API: (.+)")
DEVICE = re.compile(r"^(?:\[\s*[\d.]+\] )?\s+Device: (.+)")
DRIVER = re.compile(r"^(?:\[\s*[\d.]+\] )?\s+Driver: (.+)")
FRAMETIME = re.compile(
    r"frametime: (exit|60 s): (\d+) frames in ([\d.]+) s, mean ([\d.]+) fps, 1% low ([\d.]+) fps, "
    r"over 25 ms (\d+), 50 ms (\d+), 100 ms (\d+)"
)
STAMP = re.compile(r"^\[\s*[\d.]+\] ")


def frame_fields(exit_line: tuple[str, ...] | None, windows: list[tuple[str, ...]]) -> dict[str, str]:
    """The frame-time fields from the exit summary, or else from the 60 s windows added up."""
    if exit_line:
        _frames, secs, mean, low, o25, o50, o100 = exit_line
        return {"frames_from": "exit", "run_s": secs, "fps_mean": mean, "fps_low1": low,
                "over_25ms": o25, "over_50ms": o50, "over_100ms": o100}  # fmt: skip
    if not windows:
        return {}
    frames = sum(int(w[0]) for w in windows)
    secs = sum(float(w[1]) for w in windows)
    return {
        "frames_from": f"{len(windows)}x60s",
        "run_s": f"{secs:.1f}",
        "fps_mean": f"{frames / secs:.1f}" if secs else "",
        "fps_low1": f"{min(float(w[3]) for w in windows):.1f}",
        "over_25ms": str(sum(int(w[4]) for w in windows)),
        "over_50ms": str(sum(int(w[5]) for w in windows)),
        "over_100ms": str(sum(int(w[6]) for w in windows)),
    }


def row(text: str) -> dict[str, str]:
    r = dict.fromkeys(FIELDS, "")
    seen: set[str] = set()   # boot milestones; the last one new to the log is how far it got
    exit_line: tuple[str, ...] | None = None
    windows: list[tuple[str, ...]] = []
    for line in text.splitlines():
        if m := FRAMETIME.search(line):
            if m[1] == "exit":
                exit_line = m.groups()[1:]
            else:
                windows.append(m.groups()[1:])
        elif (m := VERSION.search(line)) and not r["version"]:
            r["version"] = m[1]
        elif (m := OS.search(line)) and not r["os"]:
            r["os"] = m[1].strip()
        elif (m := CPU.search(line)) and not r["cpu"]:
            r["cpu"], r["threads"], r["ram_mib"] = m[1].strip(), m[2], m[3]
        elif (m := API.search(line)) and not r["api"]:
            r["api"] = m[1].strip()
        elif (m := DEVICE.search(line)) and not r["gpu"]:
            r["gpu"] = m[1].strip()
        elif (m := DRIVER.search(line)) and not r["driver"]:
            r["driver"] = m[1].strip()
        elif not r["error"] and FATAL.search(line):
            r["error"] = STAMP.sub("", line).strip()[:160]
        for name, pattern in MILESTONES:
            if name not in seen and pattern.search(line):
                seen.add(name)
                r["reached"] = name
    r.update(frame_fields(exit_line, windows))
    return r


def main() -> None:
    ap = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    ap.add_argument("--json", action="store_true")
    ap.add_argument("logs", nargs="+", type=Path)
    a = ap.parse_args()
    if not a.json:
        print("log\t" + "\t".join(FIELDS))
    for p in a.logs:
        r = row(p.read_text(errors="replace"))
        print(json.dumps({"log": str(p), **r}) if a.json else f"{p}\t" + "\t".join(r[f] for f in FIELDS))


if __name__ == "__main__":
    main()
