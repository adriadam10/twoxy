#!/usr/bin/env python3
"""Census of what would stop SB4E01 at run time, from the DOL alone: every GX fatal stub and every function that
builds a hardware address without a native, with who calls it and whether the game can reach it.

Why: a boot run only shows the first stop, and each run costs a build and a minute. The DOL already says which of
those functions are called at all and from where, so they are fixed in one batch before the next run.
Reachability, over Garigari's functions (CC0 symbols.txt with sizes):
  - "boot": from __start through direct calls (bl), not entering functions the runtime replaces with a native;
  - "taken": its address sits in data (a vtable, a callback table) or is built in a register (lis + addi/ori: a
    thread entry, a callback argument), or it is reached by bl from such a function;
  - "module": with --disc, reached by bl from a function an RSO module of the disc imports (the module's own code is
    translated with the DOL: recomp.yml inputs.rso);
  - "dead": none of these (nothing calls it or holds its address).
Indirect calls through registers are not followed, so "boot" is a lower bound and "taken" the rest of what can run.
Code that is not in the DOL is listed too (kind "module"): the SDK's module loaders (RSO, REL) and the copy of code
into the exception vectors, whose callers run code the translation never saw; with --disc, the module files the
disc carries (*.rso, *.rel, *.sel). twoxy 16/12/2026: the first frame came, then the game jumped into
HomeButtonMenuWrapperRSO.rso, which this census did not list.
Usage: tools/symbols/census.py --smg2 SMG2_SYMBOLS [--dol DOL] [--runtime DIR] [--disc DIR] [--all]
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

SIZED = re.compile(
    r"^(\S+) = \.\w+:0x([0-9A-Fa-f]{8}); // type:function size:0x([0-9A-Fa-f]+)"
)
STUB = re.compile(r"GX_FATAL_STUB\(([0-9A-Fa-f]{8}),")
# The SDK entry points that run code from outside the DOL: RSO and REL module linking, and the copy of the exception
# handlers to low memory.
LOADER = re.compile(
    r"^(RSO(Link\w*|StaticLocateObject|Relocate\w*)|OSLink\w*|__OSInitSystemCall|__OSExceptionInit)$"
)
MODULE_FILES = ("*.rso", "*.rel", "*.sel")
ROOT = Path(__file__).resolve().parents[2]


def direct_calls(dol, address, size):
    """The functions `address` calls directly: every bl, and every b that leaves the function (a tail call: twoxy
    16/12/2026, boot10 stopped in GXSetTexCoordCylWrap, which the census called dead because MiiFaceIconHolder and
    MiiFaceRecipe reach the Mii drawing code with b)."""
    calls = set()
    for index, word in enumerate(dol.words(address, size) or ()):
        if word >> 26 == 18 and not word & 2:  # b / bl, relative
            offset = word & 0x03FFFFFC
            offset -= 0x04000000 if offset & 0x02000000 else 0
            target = (address + 4 * index + offset) & 0xFFFFFFFF
            if word & 1 or not address <= target < address + size:
                calls.add(target)
    return calls


def address_taken(dol, starts):
    """Function starts held in data (vtables, callback tables) or built in a register by code (lis + addi/ori)."""
    taken = set()
    for start, blob in dol.sections:
        words = struct.unpack(f">{len(blob) // 4}I", blob[: len(blob) // 4 * 4])
        if start not in dol.text:  # Dol leaves empty sections out: SMG2 has 2 text sections, not 7
            taken.update(word for word in words if word in starts)
            continue
        high = {}
        for word in words:
            op, rd, ra, imm = (
                word >> 26,
                (word >> 21) & 31,
                (word >> 16) & 31,
                word & 0xFFFF,
            )
            if op == 15 and ra == 0:
                high[rd] = imm << 16
            elif op in (14, 24) and ra in high:
                target = (
                    high[ra] + (imm - 0x10000 if op == 14 and imm & 0x8000 else imm)
                ) & 0xFFFFFFFF
                if target in starts:
                    taken.add(target)
    return taken


def module_imports(disc, dol):
    """{path: addresses} of the DOL functions each RSO module on the disc imports, by name through the static module's
    .sel (sections 1 and 2 are the DOL's .init and .text). Formats as in wiikit's rso.py (vs-sr-dev/wiikit, MIT)."""
    u32 = lambda data, offset: struct.unpack_from(">I", data, offset)[0]

    def name(data, offset):
        return data[offset : data.index(b"\0", offset)].decode("ascii", "replace")

    text = [start for start, _ in dol.sections[:2]]
    exports = {}
    for sel in disc.rglob("*.sel"):
        data = sel.read_bytes()
        table, length, names = u32(data, 0x40), u32(data, 0x44), u32(data, 0x48)
        for k in range(table, table + length, 16):
            section = u32(data, k + 8)
            if section in (1, 2):
                exports[name(data, names + u32(data, k))] = text[section - 1] + u32(
                    data, k + 4
                )
    found = {}
    for path in sorted(disc.rglob("*.rso")):
        data = path.read_bytes()
        table, length, names = u32(data, 0x4C), u32(data, 0x50), u32(data, 0x54)
        imported = (
            name(data, names + u32(data, k)) for k in range(table, table + length, 12)
        )
        found[path] = {exports[n] for n in imported if n in exports}
    return found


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
    parser.add_argument(
        "--disc", type=Path, help="the extracted disc (game/), to list its module files"
    )
    parser.add_argument("--all", action="store_true")
    args = parser.parse_args()

    functions = {}
    for line in args.smg2.read_text().splitlines():
        if match := SIZED.match(line):
            functions[int(match.group(2), 16)] = (
                match.group(1),
                int(match.group(3), 16),
            )
    dol = Dol(args.dol)
    graph = {
        address: direct_calls(dol, address, size)
        for address, (_, size) in functions.items()
    }
    callers = collections.defaultdict(set)
    for caller, callees in graph.items():
        for callee in callees:
            callers[callee].add(caller)

    registered = set()
    for path in args.runtime.rglob("*.cpp"):
        registered.update(
            int(a, 16)
            for a, _ in REGISTRATION.findall(path.read_text(errors="replace"))
        )
    stubs = {
        int(a, 16)
        for a in STUB.findall(
            (args.runtime / "src/hle/gx/gx_fatal_stubs.cpp").read_text()
        )
    }
    natives = registered - stubs

    by_address = {f"{a:08X}": name for a, (name, _) in functions.items()}
    mmio = {
        int(row.split()[0], 16)
        for row in mmio_without_native(
            args.dol, by_address, {f"{a:08X}" for a in registered}
        )
    }
    loaders = {
        a
        for a, (name, _) in functions.items()
        if LOADER.match(name) and a not in natives
    }
    targets = (
        {a: "gx-stub" for a in stubs}
        | {a: "mmio" for a in mmio}
        | {a: "module" for a in loaders}
    )

    boot = reach([0x80004050], graph, natives)
    taken = reach(address_taken(dol, set(functions)), graph, natives)
    imports = module_imports(args.disc, dol) if args.disc else {}
    module = reach(set().union(*imports.values()), graph, natives) if imports else set()
    rows = collections.Counter()
    for address in sorted(
        targets, key=lambda a: (a not in boot, a not in taken, a not in module, a)
    ):
        level = (
            "boot"
            if address in boot
            else "taken"
            if address in taken
            else "module"
            if address in module
            else "dead"
        )
        rows[level] += 1
        if level == "dead" and not args.all:
            continue
        names = sorted(functions[c][0] for c in callers[address] if c in functions)
        shown = ", ".join(n[:40] for n in names[:4]) + (
            f" +{len(names) - 4}" if len(names) > 4 else ""
        )
        print(
            f"{level:6} 0x{address:08X} {functions[address][0]:32} {targets[address]:7} {shown}"
        )
    print(
        f"{len(targets)} functions: "
        + ", ".join(f"{rows[k]} {k}" for k in ("boot", "taken", "module", "dead"))
    )
    if args.disc:
        files = sorted(p for pattern in MODULE_FILES for p in args.disc.rglob(pattern))
        for path in files:
            line = f"module file {path.relative_to(args.disc)} ({path.stat().st_size} bytes)"
            if path in imports:
                line += f": imports {len(imports[path])} DOL functions"
            print(line)
        print(
            f"{len(files)} module files on the disc: code the DOL loads at run time, to translate with it"
        )


if __name__ == "__main__":
    main()
