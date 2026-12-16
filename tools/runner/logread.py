"""What a boot run's log says, as data: the boot milestones reached, the last frame, the end line and how it ended.

The end is one of a closed list (OUTCOMES), so a run is read in one word instead of grepping its log. From
mkw-recomp's tools/runner/logread.py (MIT, same author), with SMG2's boot milestones instead of race phases.
"""

from __future__ import annotations

import re
from collections.abc import Iterator
from dataclasses import dataclass, field
from pathlib import Path

OUTCOMES = {
    "exit": "the run ended itself: ctl exit or the guest entry returned",
    "fatal": "the runtime stopped on an error (a GX call without Aurora, a runtime error, a crash report)",
    "crashed": "the process ended without an end line nor a kill (a crash the runtime did not log)",
    "killed_timeout": "killed at the wall-clock limit (--seconds)",
    "killed_oom": "killed before its limit by a SIGKILL nobody asked for: the job's memory cap or the OOM killer",
    "stopped": "stopped on purpose (ctl.py NAME stop)",
    "running": "still running",
}

# Boot milestones in the order a boot reaches them: the first line of each.
MILESTONES = [
    ("os_init", re.compile(r"RVL_SDK - OS ")),
    ("dvd", re.compile(r"\[dvd\] disc index: ")),
    ("gx_init", re.compile(r"\[gx\] GX initialized")),
    ("first_frame", re.compile(r"\[gx\] GXCopyDisp #1 ")),
    ("home_menu_rso", re.compile(r"RSO HomeButtonMenuWrapperRSO: .*prelinked")),
    ("mii_library", re.compile(r"RVL_SDK - RFL ")),
    ("wii_remote", re.compile(r"Wii Remote \d \(emulated.*\) connected")),
]
FRAME = re.compile(r"GXCopyDisp #(\d+) |\[ctl\] .*\bframe (\d+)")
END = re.compile(r"\[ctl\] exit at frame|\[runtime\] \S+ => 0x")
FATAL = re.compile(r"has no Aurora implementation|Runtime error: |crash artifacts written|fatal signal")
WARN = re.compile(r"AccessViolation ")


@dataclass
class LogFacts:
    milestones: dict[str, int] = field(default_factory=dict)   # name -> line number of its first line
    last_frame: int = 0
    end_line: str | None = None
    fatal: list[str] = field(default_factory=list)
    warnings: list[str] = field(default_factory=list)
    warning_count: int = 0


def tail(path: Path, offset: int = 0) -> Iterator[tuple[str, int]]:
    """The whole lines written past byte offset, each with the offset just after it. A last line still being written
    is left for the next call."""
    try:
        with path.open("rb") as f:
            f.seek(offset)
            data = f.read()
    except FileNotFoundError:
        return
    pos = offset
    for raw in data.splitlines(keepends=True):
        if not raw.endswith(b"\n"):
            return
        pos += len(raw)
        yield raw.decode(errors="replace").rstrip("\r\n"), pos


def read(path: Path) -> LogFacts:
    f = LogFacts()
    if not path.exists():
        return f
    for number, line in enumerate(path.read_text(errors="replace").splitlines(), 1):
        for name, pattern in MILESTONES:
            if name not in f.milestones and pattern.search(line):
                f.milestones[name] = number
        for m in FRAME.finditer(line):
            f.last_frame = max(f.last_frame, int(m[1] or m[2]))
        if FATAL.search(line) and len(f.fatal) < 3:
            f.fatal.append(line.strip()[:200])
        if WARN.search(line):
            f.warning_count += 1
            if len(f.warnings) < 3:
                f.warnings.append(line.strip()[:200])
        if f.end_line is None and END.search(line):
            f.end_line = line.strip()[:200]
    return f


def outcome(f: LogFacts, *, signal: int | None, timed_out: bool, stopped: bool) -> str:
    """The run's end. signal: the one that killed the process (9 for SIGKILL), or None when it exited."""
    if f.fatal:
        return "fatal"
    if f.end_line:
        return "exit"
    if stopped:
        return "stopped"
    if timed_out:
        return "killed_timeout"
    if signal == 9:
        return "killed_oom"
    return "crashed"
