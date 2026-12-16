#!/usr/bin/env python3
"""Disassembly of SB4E01 functions straight from the DOL, with Garigari's names on every branch target.

Why: a native that calls the game's own functions (a stage jump, an HLE) needs their
arguments and the order of their calls, and the translated C++ is too verbose to read for that. The DOL is
disassembled where it is, no split or build needed.
Usage: tools/symbols/disasm.py NAME_OR_ADDRESS... [--callers] [--dol game/sys/main.dol]
         [--symbols scratchpad/ext/Garigari/config/SB4E01/symbols.txt]
  A function by its mangled name (or a part of it that names one function) or its hex address; its size comes from
  symbols.txt. --callers lists the functions with a direct call (bl or tail b) to it instead. Needs llvm-objcopy and
  llvm-objdump (any LLVM build with the PowerPC target).
"""

import argparse
import re
import subprocess
import sys
import tempfile
from pathlib import Path

from dol_match import Dol

ROOT = Path(__file__).resolve().parents[2]
SYMBOL = re.compile(r"^(\S+) = \.(\w+):0x([0-9A-Fa-f]{8}); // type:(\w+)(?: size:0x([0-9A-Fa-f]+))?")
BRANCH = re.compile(r"^(b\w*)\s+(?:([\d*+ a-z]+),\s*)?0x([0-9a-f]+)")
LIS = re.compile(r"^lis\s+(\d+),\s*(-?\d+)$")
LOW = re.compile(r"^(?:addi|ori|lwz|lhz|lbz|lfs|lfd|stw|sth|stb|stfs|stfd)\s+(\d+),\s*(?:(\d+),\s*(-?\d+)|(-?\d+)\((\d+)\))$")


def load_symbols(path):
    by_address, functions = {}, []
    for line in Path(path).read_text().splitlines():
        m = SYMBOL.match(line)
        if not m:
            continue
        name, _, address, kind, size = m.groups()
        address = int(address, 16)
        by_address.setdefault(address, name)
        if kind == "function" and size:
            functions.append((name, address, int(size, 16)))
    return by_address, functions


def find(query, functions):
    if re.fullmatch(r"(0x)?[0-9A-Fa-f]{8}", query):
        address = int(query, 16)
        hits = [f for f in functions if f[1] == address]
    else:
        hits = [f for f in functions if f[0] == query] or [f for f in functions if query in f[0]]
    if len(hits) != 1:
        names = ", ".join(h[0] for h in hits[:8]) or "none"
        sys.exit(f"disasm: {query} matches {len(hits)} functions ({names})")
    return hits[0]


def disassemble(dol, name, address, size, by_address):
    blob = dol.read(address, size)
    if blob is None:
        sys.exit(f"disasm: 0x{address:08X} is not in the DOL")
    with tempfile.TemporaryDirectory() as tmp:
        raw, elf = Path(tmp) / "f.bin", Path(tmp) / "f.o"
        raw.write_bytes(blob)
        subprocess.run(["llvm-objcopy", "-I", "binary", "-O", "elf32-powerpc", "--rename-section",
                        ".data=.text,code", str(raw), str(elf)], check=True)
        out = subprocess.run(["llvm-objdump", "-d", "--no-show-raw-insn", "--no-leading-addr",
                              "--triple=powerpc-unknown-unknown", str(elf)],
                             check=True, capture_output=True, text=True).stdout
    print(f"{name} 0x{address:08X} size 0x{size:X}")
    hi = {}   # register -> the upper half a lis put there, to show lis + addi/lwz as one address
    pc = address
    for line in out.splitlines():
        text = re.sub(r"\s*<[^>]*>$", "", line.strip()).replace("\t", " ")
        if not text or text.endswith(":") or text.startswith("Disassembly") or "file format" in text:
            continue
        note = ""
        if b := BRANCH.match(text):
            # objdump prints targets relative to the blob's start: make them guest addresses.
            target = (address + int(b.group(3), 16)) & 0xFFFFFFFF
            text = f"{b.group(1)} {b.group(2) + ', ' if b.group(2) else ''}0x{target:08X}"
            note = by_address.get(target, "")
        elif m := LIS.match(text):
            hi[int(m.group(1))] = (int(m.group(2)) << 16) & 0xFFFFFFFF
        elif m := LOW.match(text):
            base = int(m.group(2) or m.group(5))
            if base in hi:
                value = (hi[base] + int(m.group(3) or m.group(4))) & 0xFFFFFFFF
                note = f"0x{value:08X} {by_address.get(value, '')}".rstrip()
        print(f"  {pc:08X}: {text}" + (f"    ; {note}" if note else ""))
        pc += 4


def callers(dol, target, functions):
    """The functions holding a bl or b (relative, not absolute) whose destination is `target`."""
    found = []
    for name, address, size in functions:
        words = dol.words(address, size & ~3)
        for i, word in enumerate(words or ()):
            if word >> 26 != 18 or word & 2:
                continue
            offset = word & 0x03FFFFFC
            offset -= 0x04000000 if offset & 0x02000000 else 0
            if (address + 4 * i + offset) & 0xFFFFFFFF == target:
                found.append(f"  {address + 4 * i:08X} {'bl' if word & 1 else 'b '} in {name}")
    return found


def main():
    ap = argparse.ArgumentParser(description=__doc__.split("\n\n")[0])
    ap.add_argument("functions", nargs="+")
    ap.add_argument("--callers", action="store_true", help="list the direct callers instead of disassembling")
    ap.add_argument("--dol", default=ROOT / "game/sys/main.dol")
    ap.add_argument("--symbols", default=ROOT / "scratchpad/ext/Garigari/config/SB4E01/symbols.txt")
    a = ap.parse_args()
    dol = Dol(a.dol)
    by_address, functions = load_symbols(a.symbols)
    for query in a.functions:
        name, address, size = find(query, functions)
        if a.callers:
            print(f"callers of {name} 0x{address:08X}")
            print("\n".join(callers(dol, address, functions)) or "  none")
        else:
            disassemble(dol, name, address, size, by_address)


if __name__ == "__main__":
    main()
