#!/usr/bin/env python3
"""Check that every native the runtime registers sits on the SB4E01 function it names.

Why: the move from Mario Kart Wii addresses matched functions by bytes and neighbours, and one native
(GXPixModeSync) landed on its neighbour (GXTexModeSync): the game would have run the wrong function with no error.
Two checks, both against Garigari's symbols.txt (CC0):
  - a registration whose native's name is a Garigari function at another address (the native's name is its C++
    symbol without the trailing address and HLE/stub suffixes, `__` parts joined: `GX__SetDrawSync_8016ed08` ->
    `GXSetDrawSync`);
  - an entry of guest_abi/native_cpu_calls.inc (the direct-call catalog the translated code binds at compile time)
    at an address other than the one its function is registered on.
Usage: tools/symbols/check_natives.py --smg2 SMG2_SYMBOLS [--runtime DIR] [--mmio DOL]
  Exits 1 and lists the mismatches if there are any.
  --mmio DOL: instead, list the functions of DOL (game/sys/main.dol) that build a hardware register address
  (lis rX,0xCC00/0xCD00/0xCD80) and have no native: where the next "MMIO read blocked" of a boot run comes from.
"""

import argparse
import bisect
import re
import struct
import sys
from pathlib import Path

from dol_match import Dol

SYMBOL = re.compile(r"^(\S+) = \.\w+:0x([0-9A-Fa-f]{8}); // type:function")
REGISTRATION = re.compile(r"\b(?:PPC_NATIVE_OVERRIDE\w*|REGISTER_NATIVE_\w+)\(\s*(?:0x)?([0-9A-Fa-f]{8}),\s*(\w+)")
CATALOG = re.compile(r"^MKW_KNOWN_\w+\((\w{8}),\s*(\w+)", re.MULTILINE)
SUFFIX = re.compile(r"(_(HLE|hle|stub|Stub|Cpu|cpu|Entry))*(_[0-9a-fA-F]{8})?(_(HLE|hle|stub|Stub|Cpu|cpu))*$")


def plain_name(symbol: str) -> str:
    """Garigari's demangled-enough name: `GXSetDrawSync`, `DrawQuad__Q34nw4r...` -> `DrawQuad`."""
    return symbol if symbol.startswith("__") and "__" not in symbol[2:] else symbol.split("__")[0] or symbol


def native_name(function: str) -> str:
    base = SUFFIX.sub("", function)
    joined = "".join(part for part in base.split("__") if part) or base
    return "__" + joined if base.startswith("__") else joined


def mmio_without_native(dol_path: Path, by_address: dict[str, str], registered: set[str]) -> list[str]:
    starts = sorted(int(address, 16) for address in by_address)
    found: dict[int, str] = {}
    for start, blob in Dol(dol_path).sections:
        for offset in range(0, len(blob) - 3, 4):
            word = struct.unpack_from(">I", blob, offset)[0]
            # lis rD,IMM is addis rD,0,IMM: opcode 15 with rA = 0.
            if word >> 26 != 15 or (word >> 16) & 31 or word & 0xFFFF not in (0xCC00, 0xCD00, 0xCD80):
                continue
            index = bisect.bisect_right(starts, start + offset) - 1
            if index >= 0 and f"{starts[index]:08X}" not in registered:
                found[starts[index]] = by_address[f"{starts[index]:08X}"]
    return [f"0x{address:08X} {name}" for address, name in sorted(found.items())]


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    parser.add_argument("--smg2", type=Path, required=True)
    parser.add_argument("--runtime", type=Path, default=Path(__file__).resolve().parents[2] / "runtime")
    parser.add_argument("--mmio", type=Path, metavar="DOL")
    args = parser.parse_args()

    by_address: dict[str, str] = {}
    by_name: dict[str, set[str]] = {}
    for line in args.smg2.read_text().splitlines():
        if match := SYMBOL.match(line):
            symbol, address = match.group(1), match.group(2).upper()
            by_address[address] = symbol
            by_name.setdefault(plain_name(symbol).lower(), set()).add(address)

    problems: list[str] = []
    registered: dict[str, str] = {}
    for path in sorted(args.runtime.rglob("*.cpp")):
        for address, function in REGISTRATION.findall(path.read_text(errors="replace")):
            address = address.upper()
            registered[function] = address
            if function.startswith("gx_stub_"):
                continue
            name = native_name(function).lower()
            elsewhere = by_name.get(name, set()) - {address}
            if elsewhere and address not in by_name.get(name, set()):
                problems.append(f"{path.relative_to(args.runtime)}: {function} registered at 0x{address} "
                                f"({by_address.get(address, 'no symbol')}), but {native_name(function)} is at "
                                + ", ".join(f"0x{a}" for a in sorted(elsewhere)))

    if args.mmio:
        rows = mmio_without_native(args.mmio, by_address, set(registered.values()))
        print("\n".join(rows))
        print(f"{len(rows)} functions touch MMIO without a native", file=sys.stderr)
        return 0

    catalog = args.runtime / "include/guest_abi/native_cpu_calls.inc"
    for address, function in CATALOG.findall(catalog.read_text()):
        if registered.get(function) != address.upper():
            problems.append(f"native_cpu_calls.inc: {function} at 0x{address}, registered at "
                            f"{('0x' + registered[function]) if function in registered else 'nowhere'}")

    for problem in problems:
        print(problem)
    print(f"{len(registered)} registrations checked, {len(problems)} mismatches", file=sys.stderr)
    return 1 if problems else 0


if __name__ == "__main__":
    sys.exit(main())
