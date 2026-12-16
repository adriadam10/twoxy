#!/usr/bin/env python3
"""The guest threads of a running boot: each one's state, priority, what it waits on and where it was, named.

Why: a boot that hangs with frames still coming (a black screen after a menu) is some thread waiting for another;
the OS's active thread list says which, without a debugger. Reads guest memory through the control FIFO
(ctl.py mem), walks __OSActiveThreadQueue (OS globals 0x800000DC) and names addresses from Garigari's symbols.txt.
The saved PC and LR are those of the thread's last switch: right for a waiting thread, stale for the running one.

Usage: python3 tools/runner/threads.py NAME [--symbols config/SB4E01/symbols.txt]
"""

from __future__ import annotations

import argparse
import bisect
import re
import struct
import sys
import tempfile
from pathlib import Path

import ctl
from paths import Run

ROOT = Path(__file__).resolve().parents[2]
ACTIVE_QUEUE = 0x800000DC  # __OSActiveThreadQueue: head, tail
CURRENT = 0x800000E4  # __OSCurrentThread
# OSThread fields (RVL SDK os/OSThread.h): the context, then the scheduling state.
LR, SRR0 = 0x84, 0x198
STATE, PRIORITY, QUEUE, ACTIVE_NEXT = (
    0x2C8,
    0x2D0,
    0x2DC,
    0x2FC,
)  # priority, then base priority
STATES = {0: "exited", 1: "ready", 2: "running", 4: "waiting", 8: "moribund"}
SYMBOL = re.compile(
    r"^(\S+) = \.\w+:0x([0-9A-Fa-f]{8}); // type:(\w+)(?: size:0x([0-9A-Fa-f]+))?"
)


class Names:
    """Address -> 'symbol+offset' from symbols.txt (functions and objects with their sizes)."""

    def __init__(self, path: Path) -> None:
        rows = []
        for line in path.read_text(encoding="utf-8").splitlines():
            if m := SYMBOL.match(line):
                rows.append(
                    (int(m.group(2), 16), int(m.group(4) or "0", 16), m.group(1))
                )
        rows.sort()
        self.starts = [r[0] for r in rows]
        self.rows = rows

    def __call__(self, address: int) -> str:
        if not address:
            return "-"
        i = bisect.bisect_right(self.starts, address) - 1
        if i >= 0:
            start, size, name = self.rows[i]
            if address < start + max(size, 4):
                offset = address - start
                return f"{name}+0x{offset:X}" if offset else name
        return f"0x{address:08X}"


def reader(run: Run):
    tmp = Path(tempfile.mkdtemp(prefix="threads-", dir=ROOT / "scratchpad"))

    def read(address: int, size: int) -> bytes:
        path = tmp / f"{address:08X}.bin"
        answer = ctl.send(run, ["mem", f"{address:X}", f"{size:X}", str(path)])
        if not path.exists():
            raise ctl.NotRunning(answer)
        return path.read_bytes()

    return read


def main() -> int:
    ap = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    ap.add_argument("name")
    ap.add_argument(
        "--symbols",
        type=Path,
        default=ROOT / "scratchpad/ext/Garigari/config/SB4E01/symbols.txt",
    )
    a = ap.parse_args()
    names = Names(a.symbols)
    read = reader(Run(a.name))
    try:
        head, current = (
            struct.unpack(">I", read(ACTIVE_QUEUE, 4))[0],
            struct.unpack(">I", read(CURRENT, 4))[0],
        )
        thread, seen = head, set()
        print(
            "thread      state     prio base  waits on                                 pc / lr"
        )
        while thread and thread not in seen and len(seen) < 64:
            seen.add(thread)
            blob = read(thread, 0x300)
            lr, srr0 = (
                struct.unpack_from(">I", blob, LR)[0],
                struct.unpack_from(">I", blob, SRR0)[0],
            )
            state = struct.unpack_from(">H", blob, STATE)[0]
            prio, base = struct.unpack_from(">ii", blob, PRIORITY)
            queue = struct.unpack_from(">I", blob, QUEUE)[0]
            mark = "*" if thread == current else " "
            print(
                f"{thread:08X}{mark}  {STATES.get(state, hex(state)):9} {prio:4} {base:4}  {names(queue)[:40]:40} "
                f"{names(srr0)} / {names(lr)}"
            )
            thread = struct.unpack_from(">I", blob, ACTIVE_NEXT)[0]
    except ctl.NotRunning as e:
        print(e, file=sys.stderr)
        return 1
    return 0


if __name__ == "__main__":
    sys.exit(main())
