#!/usr/bin/env python3
"""List the TEX1 textures of the J3D models (.bmd/.bdl) inside the game's RARC archives.

Why: to check what Aurora receives against what the disc holds (format, size, first bytes of each texture), and to
count formats across the whole disc before fixing a texture path.

Usage:
  python3 tools/assets/tex1.py game/files/ObjectData/BeyondTitleSky.arc [--out DIR]   # one archive; --out: raw bytes
  python3 tools/assets/tex1.py --census game/files                                   # format counts of every .arc
"""

from __future__ import annotations

import argparse
import struct
import sys
from collections import Counter
from concurrent.futures import ProcessPoolExecutor
from pathlib import Path

from rarc import rarc_files, yaz0

FORMATS = {0: "I4", 1: "I8", 2: "IA4", 3: "IA8", 4: "RGB565", 5: "RGB5A3", 6: "RGBA8", 8: "C4", 9: "C8",
           10: "C14X2", 14: "CMPR"}
BITS_PER_PIXEL = {0: 4, 1: 8, 2: 8, 3: 16, 4: 16, 5: 16, 6: 32, 8: 4, 9: 8, 10: 16, 14: 4}


def tex1_entries(model: bytes):
    """Yield (index, format, width, height, mip count, base level bytes) of a model's TEX1 block."""
    i = model.find(b"TEX1")
    if i < 0:
        return
    count = struct.unpack(">H", model[i + 8:i + 10])[0]
    headers = i + struct.unpack(">I", model[i + 0xC:i + 0x10])[0]
    for k in range(count):
        h = headers + k * 0x20
        fmt = model[h]
        width, height = struct.unpack(">HH", model[h + 2:h + 6])
        mips = model[h + 0x18]
        data_off = struct.unpack(">I", model[h + 0x1C:h + 0x20])[0]
        size = width * height * BITS_PER_PIXEL.get(fmt, 0) // 8
        yield k, fmt, width, height, mips, model[h + data_off:h + data_off + size]


def archive_models(path: Path):
    for name, data in rarc_files(yaz0(path.read_bytes())):
        if name.endswith((".bmd", ".bdl")):
            yield name, data


def list_archive(path: Path, out: Path | None) -> None:
    for name, model in archive_models(path):
        for k, fmt, width, height, mips, data in tex1_entries(model):
            label = FORMATS.get(fmt, str(fmt))
            print(f"{name} #{k} {label} {width}x{height} mips={mips} bytes={len(data)} head={data[:8].hex()}")
            if out is not None:
                out.mkdir(parents=True, exist_ok=True)
                (out / f"{Path(name).stem}_{k}_{label}_{width}x{height}.bin").write_bytes(data)


def archive_formats(path: Path) -> Counter:
    counts: Counter = Counter()
    try:
        for _, model in archive_models(path):
            counts.update(FORMATS.get(fmt, str(fmt)) for _, fmt, *_ in tex1_entries(model))
    except (struct.error, ValueError, IndexError):
        counts["(unreadable archive)"] += 1
    return counts


def census(root: Path) -> None:
    archives = sorted(root.rglob("*.arc"))
    total: Counter = Counter()
    with ProcessPoolExecutor() as pool:
        for counts in pool.map(archive_formats, archives, chunksize=16):
            total.update(counts)
    print(f"{len(archives)} archives, {sum(v for k, v in total.items() if not k.startswith('('))} textures")
    for label, count in total.most_common():
        print(f"{count:7d} {label}")


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__.split("\n")[0])
    parser.add_argument("path", type=Path, help="a .arc file, or a folder with --census")
    parser.add_argument("--out", type=Path, help="write each texture's base level as raw bytes here")
    parser.add_argument("--census", action="store_true", help="count texture formats of every .arc under PATH")
    args = parser.parse_args()
    if args.census:
        census(args.path)
    else:
        list_archive(args.path, args.out)
    return 0


if __name__ == "__main__":
    sys.exit(main())
