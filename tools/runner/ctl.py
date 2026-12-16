#!/usr/bin/env python3
"""Commands to a running boot through its control FIFO (TWOXY_CTL, runtime/src/ctl.cpp), each answered by a "[ctl]"
line of its log; `stop` ends the run.

Usage: python3 tools/runner/ctl.py NAME shot PATH | mem ADDR SIZE PATH | frame | exit | stop

The FIFO is opened without blocking: with no reader (the run ended, or never opened it) it fails at once instead of
hanging. From mkw-recomp's tools/runner/ctl.py (MIT, same author).
"""

from __future__ import annotations

import errno
import os
import re
import signal
import sys
import time
from pathlib import Path

import logread
from paths import Run

ANSWER = re.compile(r"\[ctl\] ")
SHOT = re.compile(r"aurora::gfx::shot\] shot: (?:wrote|cannot write) ")


class NotRunning(Exception):
    pass


def log_size(run: Run) -> int:
    try:
        return run.log.stat().st_size
    except FileNotFoundError:
        return 0


def wait_line(run: Run, offset: int, pattern: re.Pattern[str], timeout: float) -> str | None:
    end = time.monotonic() + timeout
    while True:
        for ln, _ in logread.tail(run.log, offset):
            if pattern.search(ln):
                return ln
        if time.monotonic() >= end:
            return None
        time.sleep(0.05)


def send_raw(run: Run, line: str) -> None:
    try:
        fd = os.open(run.fifo, os.O_WRONLY | os.O_NONBLOCK)
    except OSError as e:
        if e.errno in (errno.ENXIO, errno.ENOENT):
            raise NotRunning(f"ctl: {run.name} is not running (no reader on {run.fifo})") from None
        raise
    try:
        os.write(fd, (line + "\n").encode())
    finally:
        os.close(fd)


def send(run: Run, args: list[str], timeout: float = 10.0) -> str:
    """One command and its answer line. Paths become absolute: the runtime's working directory is not ours."""
    args = list(args)
    if args[0] == "shot" and len(args) > 1:
        args[1] = str(Path(args[1]).absolute())
    if args[0] == "mem" and len(args) > 3:
        args[3] = str(Path(args[3]).absolute())
    before = log_size(run)
    send_raw(run, " ".join(args))
    ans = wait_line(run, before, ANSWER, timeout)
    if ans is None:
        return "ctl: no answer (is the game past its first frame?)"
    if args[0] == "shot":
        done = wait_line(run, before, SHOT, 30)
        return ans + "\n" + (done or f"ctl: timed out waiting for {args[1]}")
    return ans


def run_pids(run: Run) -> list[int]:
    """Processes writing the run's log: the game, and whatever started it."""
    target = str(run.log.resolve())
    pids = []
    for p in Path("/proc").iterdir():
        if p.name.isdigit() and int(p.name) != os.getpid():
            try:
                if os.readlink(p / "fd/1") == target:
                    pids.append(int(p.name))
            except OSError:
                continue
    return pids


def stop(run: Run) -> str:
    run.stopped.write_text(time.strftime("%F %T\n"))
    pids = run_pids(run)
    if not pids:
        run.stopped.unlink()
        raise NotRunning(f"ctl: {run.name} is not running")
    for pid in pids:
        try:
            os.kill(pid, signal.SIGTERM)
        except ProcessLookupError:
            pass
    return f"ctl: {run.name} stopped (pid {' '.join(map(str, pids))})"


def main() -> int:
    if len(sys.argv) < 3:
        print(__doc__, file=sys.stderr)
        return 2
    run = Run(sys.argv[1])
    try:
        print(stop(run) if sys.argv[2] == "stop" else send(run, sys.argv[2:]))
    except NotRunning as e:
        print(e, file=sys.stderr)
        return 1
    return 0


if __name__ == "__main__":
    sys.exit(main())
