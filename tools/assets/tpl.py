"""The TPL textures of the layouts (BLYT) in RARC archives: name, size, GX format, and `--out DIR` each as PNG."""

from __future__ import annotations

import argparse
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
from gx import NAMES, tpl_images
from rarc import rarc_files, yaz0


def main() -> int:
    ap = argparse.ArgumentParser(description=__doc__)
    ap.add_argument(
        "archives",
        type=Path,
        nargs="+",
        help="RARC (.arc) files, e.g. game/files/LayoutData/IconAButton.arc",
    )
    ap.add_argument("--out", type=Path, help="directory for <archive>_<texture>.png")
    args = ap.parse_args()
    for path in args.archives:
        for name, data in rarc_files(yaz0(path.read_bytes())):
            if not name.endswith(".tpl"):
                continue
            for n, (w, h, fmt, img) in enumerate(tpl_images(data)):
                print(f"{path.stem} {name}[{n}] {w}x{h} {NAMES.get(fmt, fmt)}")
                if args.out and img is not None:
                    args.out.mkdir(parents=True, exist_ok=True)
                    img.save(args.out / f"{path.stem}_{Path(name).stem}_{n}.png")
    return 0


if __name__ == "__main__":
    sys.exit(main())
