#!/usr/bin/env python3
"""Inventory every Mario Kart Wii PAL guest address the runtime names and find its SB4E01 counterpart by symbol name.

Why: the runtime inherited from Wiicompiled registers natives and reads guest globals at Mario Kart Wii PAL
(RMCP01) addresses. twoxy rewrites them to Super Mario Galaxy 2 (SB4E01) addresses once; this script is the table
that rewrite starts from. Both games were built with the same CodeWarrior and much of the same SDK, so a symbol name
in the Mario Kart Wii decomp's symbols.txt usually names the same function or object in Garigari's SB4E01 one.

Usage: tools/symbols/runtime_addresses.py --mkw MKW_SYMBOLS --smg2 SMG2_SYMBOLS [--out TSV]
  MKW_SYMBOLS:  config/RMCP01/symbols.txt of the Mario Kart Wii decomp (riidefi/mkw, CC0)
  SMG2_SYMBOLS: config/SB4E01/symbols.txt of Garigari (CC0)
Output (TSV, one row per distinct address): mkw address, kind (macro), files, mkw symbol, smg2 address, method.
method: name (unique name match), lowmem (fixed OS globals below 0x80004000, the same on every Wii game),
reg-name (the registration's own name, normalised), ambiguous, none.
"""

import argparse
import collections
import re
import sys
from pathlib import Path

from dol_match import Matcher

# Small-data bases (r13, r2) from each game's __init_registers.
MKW_SDA = {13: 0x8038CC00, 2: 0x8038EFA0}
SMG2_SDA = {13: 0x807D7320, 2: 0x807DECA0}

SYMBOL = re.compile(
    r"^(\S+) = \.(\w+):0x([0-9A-Fa-f]{8}); // type:(\w+)(?: size:0x([0-9A-Fa-f]+))?"
)
# Every way runtime C++ spells a guest address.
MACRO_HEX = re.compile(
    r"\b(MKW_GADDR_CT|MKW_GADDR|MKW_GUEST_FUNC|MKW_GUEST_NEXT|PPC_NATIVE_OVERRIDE_VOID|PPC_NATIVE_OVERRIDE)"
    r"\(\s*(?:0x)?([0-9A-Fa-f]{8})\b"
)
REGISTER = re.compile(r"\b(REGISTER_\w+)\(\s*0x([0-9A-Fa-f]{8})\s*,\s*(\w+)")
RAW = re.compile(r"\b0x(80[0-9A-Fa-f]{6})\b")
LOW_MEMORY_END = 0x80004000


def load_symbols(path):
    """name -> [(address, type, size)], address -> (name, type, size)."""
    by_name = collections.defaultdict(list)
    by_address = {}
    for line in Path(path).read_text(encoding="utf-8").splitlines():
        match = SYMBOL.match(line)
        if not match:
            continue
        name, _section, address, kind, size = match.groups()
        entry = (int(address, 16), kind, int(size, 16) if size else 0)
        by_name[name].append(entry)
        if entry[0] not in by_address or kind == "function":
            by_address[entry[0]] = (name, kind, entry[2])
    return by_name, by_address


def registration_names(symbol):
    """Candidate SDK names from a registration's C++ name: GX__SetVtxDesc_8016d3a4 -> GXSetVtxDesc."""
    base = re.sub(r"_(80[0-9A-Fa-f]{6})(_\w+)?$", "", symbol)
    base = re.sub(r"_(HLE|hle|stub|Stub|Cpu)$", "", base)
    base = re.sub(r"_(HLE|hle)_?$", "", base)
    stripped = base.lstrip("_")
    lead = base[: len(base) - len(stripped)]
    yield base
    yield lead + stripped.replace("__", "", 1)
    yield lead + stripped.replace("__", "")


def scan(runtime):
    """address -> {"kinds": set, "files": set, "reg_names": set}."""
    found = collections.defaultdict(
        lambda: {"kinds": set(), "files": set(), "reg_names": set()}
    )
    for path in sorted(runtime.rglob("*")):
        if (
            path.suffix not in {".cpp", ".h", ".hpp", ".inc"}
            or "third_party" in path.parts
            or "tests" in path.parts
        ):
            continue
        if path.name == "guest_versions.inc":
            continue
        text = path.read_text(encoding="utf-8", errors="replace")
        rel = str(path.relative_to(runtime.parent))
        spans = []
        for match in REGISTER.finditer(text):
            entry = found[int(match.group(2), 16)]
            entry["kinds"].add(match.group(1))
            entry["files"].add(rel)
            entry["reg_names"].add(match.group(3))
            spans.append(match.span(2))
        for match in MACRO_HEX.finditer(text):
            entry = found[int(match.group(2), 16)]
            entry["kinds"].add(match.group(1))
            entry["files"].add(rel)
            if match.group(1).startswith("PPC_NATIVE"):
                name = re.match(r"\s*,\s*(\w+)", text[match.end() :])
                if name:
                    entry["reg_names"].add(name.group(1))
            spans.append(match.span(2))
        for match in RAW.finditer(text):
            if any(start <= match.start(1) < end for start, end in spans):
                continue
            entry = found[int(match.group(1), 16)]
            entry["kinds"].add("raw")
            entry["files"].add(rel)
    return found


def main():
    parser = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    parser.add_argument("--mkw", required=True)
    parser.add_argument("--smg2", required=True)
    parser.add_argument(
        "--runtime", default=str(Path(__file__).resolve().parents[2] / "runtime")
    )
    parser.add_argument(
        "--mkw-dol", help="Mario Kart Wii PAL main.dol: match the rest by bytes"
    )
    parser.add_argument("--smg2-dol", help="SB4E01 main.dol (with --mkw-dol)")
    parser.add_argument("--out")
    args = parser.parse_args()

    mkw_by_name, mkw_by_address = load_symbols(args.mkw)
    smg2_by_name, smg2_by_address = load_symbols(args.smg2)
    found = scan(Path(args.runtime))
    matcher, mkw_objects = None, []
    if args.mkw_dol and args.smg2_dol:

        def functions(by_address):
            return {
                a: (n, s)
                for a, (n, k, s) in by_address.items()
                if k == "function" and s
            }

        matcher = Matcher(
            args.mkw_dol,
            functions(mkw_by_address),
            MKW_SDA,
            args.smg2_dol,
            functions(smg2_by_address),
            SMG2_SDA,
        )
        mkw_objects = sorted(
            (a, s)
            for entries in mkw_by_name.values()
            for a, k, s in entries
            if k != "function" and s
        )

    rows = []
    stats = collections.Counter()
    for address in sorted(found):
        entry = found[address]
        symbol = mkw_by_address.get(address, ("", "", 0))[0]
        target, method = "", "none"
        if address < LOW_MEMORY_END:
            target, method = f"{address:08X}", "lowmem"
        else:
            candidates = (
                [symbol]
                if symbol and not re.match(r"^(lbl|fn|func|sym|jumptable)_", symbol)
                else []
            )
            for reg in sorted(entry["reg_names"]):
                candidates += [
                    name for name in registration_names(reg) if name not in candidates
                ]
            for index, name in enumerate(candidates):
                hits = smg2_by_name.get(name, [])
                if len(hits) == 1:
                    target = f"{hits[0][0]:08X}"
                    method = "name" if index == 0 and name == symbol else "reg-name"
                    break
                if hits and method == "none":
                    method = "ambiguous"
            if not target and matcher:
                resolved, how = matcher.resolve(address, mkw_objects)
                if resolved is not None:
                    target, method = f"{resolved:08X}", how
                elif how == "absent":
                    method = how
        stats[method] += 1
        rows.append(
            (
                f"{address:08X}",
                ",".join(sorted(entry["kinds"])),
                ",".join(sorted(entry["files"])),
                symbol,
                target,
                method,
            )
        )

    lines = ["mkw\tkind\tfiles\tmkw_symbol\tsmg2\tmethod"] + [
        "\t".join(row) for row in rows
    ]
    if args.out:
        Path(args.out).write_text("\n".join(lines) + "\n", encoding="utf-8")
    else:
        print("\n".join(lines))
    print(f"{len(rows)} addresses: {dict(stats)}", file=sys.stderr)


if __name__ == "__main__":
    main()
