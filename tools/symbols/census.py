#!/usr/bin/env python3
"""Census of what would stop SB4E01 at run time, from the DOL alone: every GX fatal stub and every function that
builds a hardware address without a native, with who calls it and whether the game can reach it.

Why: a boot run only shows the first stop, and each run costs a build and a minute. The DOL already says which of
those functions are called at all and from where, so they are fixed in one batch before the next run.
Reachability, over Garigari's functions (CC0 symbols.txt with sizes):
  - "boot": from __start through direct calls (bl), not entering functions the runtime replaces with a native;
  - "taken": its address sits in data (a vtable, a callback table) or is built in a register (lis + addi/ori: a
    thread entry, a callback argument), or it is reached by bl from such a function;
  - "dead": neither (nothing in the DOL calls it or holds its address).
Indirect calls through registers are not followed, so "boot" is a lower bound and "taken" the rest of what can run.
Usage: tools/symbols/census.py --smg2 SMG2_SYMBOLS [--dol DOL] [--runtime DIR] [--all]
  Prints one row per function: reach, address, name, kind (gx-stub, mmio), direct callers (up to 4).
  Dead functions are left out unless --all.
"""

import argparse
import collections
import re
import struct
from pathlib import Path

from check_natives import REGISTRATION, mmio_without_native
from dol_match import Dol

SIZED = re.compile(r"^(\S+) = \.\w+:0x([0-9A-Fa-f]{8}); // type:function size:0x([0-9A-Fa-f]+)")
STUB = re.compile(r'GX_FATAL_STUB\(([0-9A-Fa-f]{8}),')
ROOT = Path(__file__).resolve().parents[2]


def direct_calls(dol, address, size):
    calls = set()
    for index, word in enumerate(dol.words(address, size) or ()):
        if word >> 26 == 18 and word & 1:  # bl
            offset = word & 0x03FFFFFC
            offset -= 0x04000000 if offset & 0x02000000 else 0
            calls.add((address + 4 * index + offset) & 0xFFFFFFFF)
    return calls


def address_taken(dol, starts):
    """Function starts held in data (vtables, callback tables) or built in a register by code (lis + addi/ori)."""
    taken = set()
    for index, (_start, blob) in enumerate(dol.sections):
        words = struct.unpack(f">{len(blob) // 4}I", blob[: len(blob) // 4 * 4])
        if index >= 7:  # sections 0-6 are text
            taken.update(word for word in words if word in starts)
            continue
        high = {}
        for word in words:
            op, rd, ra, imm = word >> 26, (word >> 21) & 31, (word >> 16) & 31, word & 0xFFFF
            if op == 15 and ra == 0:
                high[rd] = imm << 16
            elif op in (14, 24) and ra in high:
                target = (high[ra] + (imm - 0x10000 if op == 14 and imm & 0x8000 else imm)) & 0xFFFFFFFF
                if target in starts:
                    taken.add(target)
    return taken


def reach(roots, graph, natives):
    seen, queue = set(roots), collections.deque(roots)
    while queue:
        node = queue.popleft()
        if node in natives:
            continue
        for callee in graph.get(node, ()):
            if callee not in seen:
                seen.add(callee)
                queue.append(callee)
    return seen


def main():
    parser = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    parser.add_argument("--smg2", type=Path, required=True)
    parser.add_argument("--dol", type=Path, default=ROOT / "game/sys/main.dol")
    parser.add_argument("--runtime", type=Path, default=ROOT / "runtime")
    parser.add_argument("--all", action="store_true")
    args = parser.parse_args()

    functions = {}
    for line in args.smg2.read_text().splitlines():
        if match := SIZED.match(line):
            functions[int(match.group(2), 16)] = (match.group(1), int(match.group(3), 16))
    dol = Dol(args.dol)
    graph = {address: direct_calls(dol, address, size) for address, (_, size) in functions.items()}
    callers = collections.defaultdict(set)
    for caller, callees in graph.items():
        for callee in callees:
            callers[callee].add(caller)

    registered = set()
    for path in args.runtime.rglob("*.cpp"):
        registered.update(int(a, 16) for a, _ in REGISTRATION.findall(path.read_text(errors="replace")))
    stubs = {int(a, 16) for a in STUB.findall((args.runtime / "src/hle/gx/gx_fatal_stubs.cpp").read_text())}
    natives = registered - stubs

    by_address = {f"{a:08X}": name for a, (name, _) in functions.items()}
    mmio = {int(row.split()[0], 16) for row in mmio_without_native(args.dol, by_address, {f"{a:08X}" for a in registered})}
    targets = {a: "gx-stub" for a in stubs} | {a: "mmio" for a in mmio}

    boot = reach([0x80004050], graph, natives)
    taken = reach(address_taken(dol, set(functions)), graph, natives)
    rows = collections.Counter()
    for address in sorted(targets, key=lambda a: (a not in boot, a not in taken, a)):
        level = "boot" if address in boot else "taken" if address in taken else "dead"
        rows[level] += 1
        if level == "dead" and not args.all:
            continue
        names = sorted(functions[c][0] for c in callers[address] if c in functions)
        shown = ", ".join(n[:40] for n in names[:4]) + (f" +{len(names) - 4}" if len(names) > 4 else "")
        print(f"{level:5} 0x{address:08X} {functions[address][0]:32} {targets[address]:7} {shown}")
    print(f"{len(targets)} functions: " + ", ".join(f"{rows[k]} {k}" for k in ("boot", "taken", "dead")))


if __name__ == "__main__":
    main()
