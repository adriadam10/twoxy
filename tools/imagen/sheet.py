# /// script
# dependencies = ["pillow", "numpy"]
# ///
"""A boot run's shots on one contact sheet, each labelled with its frame and what it holds (black, flat or image).

Why: a boot leaves a shot every N frames (tools/runner/launch.py); one sheet says what the boot showed and when, and
the label says it without looking: a black or flat frame is the first thing to tell from a drawn one. From
mkw-recomp's tools/imagen/sheet.py and maxlum.py (MIT, same author).

Usage: uv run tools/imagen/sheet.py DIR [--out SHEET.png] [--cols 4]
  Prints one line per shot: frame, mean RGB, brightest pixel, share of pixels off the most common colour, verdict.
"""

import argparse
import re
from pathlib import Path

import numpy as np
from PIL import Image, ImageDraw

W, H, LABEL = 320, 156, 14


def verdict(a: np.ndarray) -> tuple[str, float, int]:
    """black: nothing brighter than 10/255; flat: under 1 % of pixels off the most common colour; else image."""
    peak = int(a.max())
    flat = a.reshape(-1, 3)
    _colours, counts = np.unique(flat, axis=0, return_counts=True)
    off = 1 - counts.max() / len(flat)
    if peak <= 10:
        return "black", off, peak
    return ("flat" if off < 0.01 else "image"), off, peak


def main() -> None:
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("dir", type=Path)
    ap.add_argument("--out", type=Path)
    ap.add_argument("--cols", type=int, default=4)
    o = ap.parse_args()

    shots = sorted(o.dir.glob("frame_*.png"))
    if not shots:
        raise SystemExit(f"no frame_*.png in {o.dir}")
    rows = (len(shots) + o.cols - 1) // o.cols
    sheet = Image.new("RGB", (o.cols * W, rows * (H + LABEL)), "black")
    draw = ImageDraw.Draw(sheet)
    for i, p in enumerate(shots):
        frame = int(re.sub(r"\D", "", p.stem))
        im = Image.open(p).convert("RGB")
        what, off, peak = verdict(np.asarray(im.resize((W, H))))
        mean = np.asarray(im, float).mean((0, 1)) / 255
        print(f"{frame} mean {' '.join(f'{v:.3f}' for v in mean)} max {peak} off {off:.3f} {what}")
        x, y = i % o.cols * W, i // o.cols * (H + LABEL)
        sheet.paste(im.resize((W, H)), (x, y + LABEL))
        draw.text((x + 2, y), f"{frame} {what}", fill="yellow")
    out = o.out or o.dir / "sheet.png"
    sheet.save(out)
    print(f"wrote {out}")


if __name__ == "__main__":
    main()
