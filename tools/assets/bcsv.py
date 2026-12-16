#!/usr/bin/env python3
"""Print the BCSV tables (JMap) inside one of the game's RARC archives.

Why: the game drives much of its behaviour from these tables (which music each stage plays, sound parameters, object
settings); reading them says what the console does without booting the game.

Field names are stored as a hash; they are resolved against every string of `main.dol` and of the archive's own
tables, and shown as `#hash` when none matches.

Usage:
  python3 tools/assets/bcsv.py game/files/AudioRes/Info/StageBgmInfo.arc [--table NAME] [--grep TEXT]
"""

from __future__ import annotations

import argparse
import re
import struct
from pathlib import Path

from rarc import rarc_files, yaz0

DOL = Path(__file__).resolve().parents[2] / "game" / "sys" / "main.dol"


def jmap_hash(name: bytes) -> int:
    h = 0
    for c in name:
        h = (h * 31 + (c - 256 if c >= 0x80 else c)) & 0xFFFFFFFF
    return h


def known_names(*blobs: bytes) -> dict[int, str]:
    names: dict[int, str] = {}
    for blob in blobs:
        for word in re.findall(rb"[\x20-\x7e]{2,64}", blob):
            names.setdefault(jmap_hash(word), word.decode())
            # Numbered columns (Name0..Name9) are only in the DOL as the format string the game prints them with.
            if b"%d" in word:
                for digit in range(10):
                    numbered = word.replace(b"%d", str(digit).encode())
                    names.setdefault(jmap_hash(numbered), numbered.decode())
    return names


def read_table(data: bytes, names: dict[int, str]) -> tuple[list[str], list[list]]:
    count, nfields, entries, size = struct.unpack(">IIII", data[:16])
    strings = entries + count * size
    fields = []
    for k in range(nfields):
        h, mask, off, shift, kind = struct.unpack(">IIHBB", data[16 + k * 12:28 + k * 12])
        fields.append((names.get(h, f"#{h:08x}"), mask, off, shift, kind))
    rows = []
    for r in range(count):
        base = entries + r * size
        row = []
        for _, mask, off, shift, kind in fields:
            at = base + off
            if kind == 0 or kind == 3:
                value = (struct.unpack(">I", data[at:at + 4])[0] & mask) >> shift
            elif kind == 4:
                value = (struct.unpack(">H", data[at:at + 2])[0] & mask) >> shift
            elif kind == 5:
                value = (data[at] & mask) >> shift
            elif kind == 2:
                value = struct.unpack(">f", data[at:at + 4])[0]
            elif kind == 6:
                s = strings + struct.unpack(">I", data[at:at + 4])[0]
                value = data[s:data.index(b"\0", s)].decode("shift_jis", "replace")
            elif kind == 1:
                value = data[at:at + 32].split(b"\0")[0].decode("shift_jis", "replace")
            else:
                value = f"?type{kind}"
            row.append(value)
        rows.append(row)
    return [f[0] for f in fields], rows


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__.split("\n")[0])
    parser.add_argument("archive", type=Path, help="a .arc file with .bcsv tables")
    parser.add_argument("--table", help="only this table (file name inside the archive)")
    parser.add_argument("--grep", help="only rows with a cell that contains this text")
    args = parser.parse_args()
    files = [(n, d) for n, d in rarc_files(yaz0(args.archive.read_bytes())) if n.endswith(".bcsv")]
    names = known_names(DOL.read_bytes() if DOL.exists() else b"", *(d for _, d in files))
    for name, data in files:
        if args.table and name != args.table:
            continue
        header, rows = read_table(data, names)
        print(f"== {name}: {len(rows)} rows")
        print("\t".join(header))
        for row in rows:
            if args.grep and not any(args.grep in str(v) for v in row):
                continue
            print("\t".join(str(v) for v in row))
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
