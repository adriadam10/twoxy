#!/usr/bin/env python3
"""Rewrite the runtime's Mario Kart Wii PAL guest addresses to their SB4E01 counterparts, from the table written by
runtime_addresses.py.

Why: the runtime moves to SMG2 addresses once (no region table in between). A row with an SB4E01 address is
rewritten wherever the runtime spells it (a registration, MKW_GADDR and its kin, a 0x literal); a row marked absent
(SMG2 does not link the function) loses its registration line; a row with no counterpart is left as it is and listed,
to be settled by hand.

Usage: tools/symbols/apply_runtime_addresses.py TABLE.tsv [--runtime DIR] [--apply]
  Without --apply it only reports what it would change.
Skips hle/gx/gx_fatal_stubs.cpp (regenerated for SMG2 as a whole) and guest_abi/guest_versions.inc.
"""

import argparse
import collections
import re
import sys
from pathlib import Path

MACRO = re.compile(
    r"\b(MKW_GADDR_CT|MKW_GADDR|MKW_GUEST_FUNC|MKW_GUEST_NEXT|PPC_NATIVE_OVERRIDE_VOID|PPC_NATIVE_OVERRIDE)"
    r"(\(\s*)(0x)?([0-9A-Fa-f]{8})\b"
)
LITERAL = re.compile(r"\b0x(80[0-9A-Fa-f]{6})\b")
REGISTRATION_LINE = re.compile(
    r"^\s*(REGISTER_\w+\(\s*0x|PPC_NATIVE_OVERRIDE\w*\(\s*(?:0x)?)([0-9A-Fa-f]{8})\b"
)
SKIPPED = {"gx_fatal_stubs.cpp", "guest_versions.inc"}


def load_table(path):
    rows = {}
    lines = Path(path).read_text(encoding="utf-8").splitlines()
    for line in lines[1:]:
        mkw, _kind, files, symbol, smg2, method = line.split("\t")
        rows[int(mkw, 16)] = {
            "files": files,
            "symbol": symbol,
            "smg2": smg2,
            "method": method,
        }
    return rows


def rewrite(text, rows, changes):
    """The text with mapped addresses rewritten and registrations of absent functions removed."""
    kept = []
    dropping = (
        False  # inside a removed registration that spans several lines, until its ';'
    )
    for line in text.splitlines(keepends=True):
        if dropping:
            dropping = not line.rstrip().endswith(";")
            continue
        registration = REGISTRATION_LINE.match(line)
        if registration:
            row = rows.get(int(registration.group(2), 16))
            if row and row["method"] == "absent":
                changes["removed"] += 1
                dropping = not line.split("//")[0].rstrip().endswith(";")
                continue
        kept.append(line)
    text = "".join(kept)

    def target(address_text):
        row = rows.get(int(address_text, 16))
        if row and row["smg2"] and row["method"] != "absent":
            return row["smg2"].upper()
        return None

    def macro(match):
        new = target(match.group(4))
        if new is None:
            return match.group(0)
        changes["rewritten"] += 1
        return f"{match.group(1)}{match.group(2)}{match.group(3) or ''}{new}"

    def literal(match):
        new = target(match.group(1))
        if new is None:
            return match.group(0)
        changes["rewritten"] += 1
        return f"0x{new}"

    return LITERAL.sub(literal, MACRO.sub(macro, text))


def main():
    parser = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    parser.add_argument("table")
    parser.add_argument(
        "--runtime", default=str(Path(__file__).resolve().parents[2] / "runtime")
    )
    parser.add_argument("--apply", action="store_true")
    args = parser.parse_args()

    rows = load_table(args.table)
    runtime = Path(args.runtime)
    totals = collections.Counter()
    for path in sorted(runtime.rglob("*")):
        if path.suffix not in {".cpp", ".h", ".hpp", ".inc"} or path.name in SKIPPED:
            continue
        if "third_party" in path.parts or "tests" in path.parts:
            continue
        text = path.read_text(encoding="utf-8")
        changes = collections.Counter()
        new_text = rewrite(text, rows, changes)
        if new_text != text:
            totals.update(changes)
            totals["files"] += 1
            print(f"{path.relative_to(runtime.parent)}: {dict(changes)}")
            if args.apply:
                path.write_text(new_text, encoding="utf-8")
    left = [
        (a, r)
        for a, r in sorted(rows.items())
        if r["method"] == "none" and "gx_fatal_stubs" not in r["files"]
    ]
    print(
        f"{'applied' if args.apply else 'dry run'}: {dict(totals)}; {len(left)} without a counterpart:",
        file=sys.stderr,
    )
    for address, row in left:
        print(
            f"  {address:08X} {row['symbol'] or '-'} ({row['files']})", file=sys.stderr
        )


if __name__ == "__main__":
    main()
