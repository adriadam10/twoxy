"""BRFNT fonts (NW4R): the glyph sheets and the character map of a font inside a RARC archive.

`--out DIR` writes each sheet as PNG and a contact sheet with every mapped character over its cell, labelled with its
code, to see which cell is which icon (PictureFont).
"""

from __future__ import annotations

import argparse
import struct
import sys
from pathlib import Path

from PIL import Image, ImageDraw

sys.path.insert(0, str(Path(__file__).resolve().parent))
from gx import decode
from rarc import rarc_files, yaz0


def parse(data: bytes) -> dict:
    """The glyph grid, sheets and code -> glyph index map of a BRFNT."""
    if data[:4] != b"RFNT":
        raise ValueError("not a BRFNT")
    sections: dict[bytes, list[int]] = {}
    off = struct.unpack(">H", data[12:14])[0]
    while off + 8 <= len(data):
        tag, size = data[off : off + 4], struct.unpack(">I", data[off + 4 : off + 8])[0]
        sections.setdefault(tag, []).append(off)
        if size == 0:
            break
        off += size
    t = sections[b"TGLP"][0] + 8
    (
        cell_w,
        cell_h,
        baseline,
        max_w,
        sheet_size,
        sheet_num,
        fmt,
        cols,
        rows,
        sw,
        sh,
        data_off,
    ) = struct.unpack(">BBBBIHHHHHHI", data[t : t + 24])
    sheets = [
        decode(fmt, data[data_off + n * sheet_size :], sw, sh) for n in range(sheet_num)
    ]
    cmap: dict[int, int] = {}
    for c in sections.get(b"CMAP", []):
        first, last, method = struct.unpack(">HHH", data[c + 8 : c + 14])
        body = c + 20
        if method == 0:  # direct
            base = struct.unpack(">H", data[body : body + 2])[0]
            cmap.update({code: base + code - first for code in range(first, last + 1)})
        elif method == 1:  # table
            for code in range(first, last + 1):
                idx = struct.unpack(
                    ">H",
                    data[body + 2 * (code - first) : body + 2 * (code - first) + 2],
                )[0]
                if idx != 0xFFFF:
                    cmap[code] = idx
        else:  # scan
            count = struct.unpack(">H", data[body : body + 2])[0]
            for k in range(count):
                code, idx = struct.unpack(
                    ">HH", data[body + 2 + 4 * k : body + 6 + 4 * k]
                )
                cmap[code] = idx
    return {
        "cell": (cell_w, cell_h),
        "baseline": baseline,
        "max_width": max_w,
        "grid": (cols, rows),
        "sheet_size": (sw, sh),
        "sheets": sheets,
        "cmap": cmap,
    }


def cell_image(font: dict, idx: int) -> Image.Image:
    """The cell of glyph `idx` (cells have a 1-pixel gap to the next one)."""
    cols, rows = font["grid"]
    cw, ch = font["cell"]
    sheet, k = divmod(idx, cols * rows)
    r, c = divmod(k, cols)
    x, y = c * (cw + 1), r * (ch + 1)
    return font["sheets"][sheet].crop((x, y, x + cw, y + ch))


def contact(font: dict, scale: int = 2) -> Image.Image:
    """Every mapped character, enlarged on grey, with its code and glyph index under it."""
    cw, ch = font["cell"]
    items = sorted(font["cmap"].items())
    per_row = 10
    bw, bh = cw * scale + 16, ch * scale + 28
    rows = (len(items) + per_row - 1) // per_row
    out = Image.new("RGBA", (per_row * bw, rows * bh), (90, 90, 90, 255))
    draw = ImageDraw.Draw(out)
    for n, (code, idx) in enumerate(items):
        x, y = (n % per_row) * bw + 8, (n // per_row) * bh + 4
        glyph = cell_image(font, idx).resize(
            (cw * scale, ch * scale), Image.Resampling.NEAREST
        )
        out.alpha_composite(glyph, (x, y))
        draw.text(
            (x, y + ch * scale + 2),
            f"{code:#04x} '{chr(code)}' g{idx}",
            fill=(255, 255, 0, 255),
        )
    return out


def main() -> int:
    ap = argparse.ArgumentParser(description=__doc__)
    ap.add_argument(
        "archive",
        type=Path,
        help="RARC (.arc) with the font, e.g. LocalizeData/UsEnglish/LayoutData/Font.arc",
    )
    ap.add_argument("font", help="file name inside the archive, e.g. PictureFont.brfnt")
    ap.add_argument(
        "--out", type=Path, help="directory for the sheet PNGs and contact.png"
    )
    args = ap.parse_args()
    files = dict(rarc_files(yaz0(args.archive.read_bytes())))
    font = parse(files[args.font])
    cols, rows = font["grid"]
    print(
        f"cell {font['cell']} baseline {font['baseline']} grid {cols}x{rows} sheets {len(font['sheets'])} "
        f"of {font['sheet_size']} chars {len(font['cmap'])}"
    )
    for code, idx in sorted(font["cmap"].items()):
        print(f"{code:#06x} {chr(code)!r} glyph {idx}")
    if args.out:
        args.out.mkdir(parents=True, exist_ok=True)
        for n, sheet in enumerate(font["sheets"]):
            sheet.save(args.out / f"sheet{n}.png")
        contact(font).save(args.out / "contact.png")
    return 0


if __name__ == "__main__":
    sys.exit(main())
