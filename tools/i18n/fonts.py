# /// script
# requires-python = ">=3.12"
# dependencies = ["fonttools>=4.60", "uharfbuzz>=0.50", "polib>=1.2"]
# ///
"""The launcher's fonts besides Bubblegum Sans, written into a folder of the build: Roboto Medium (the letters
Bubblegum lacks: Cyrillic, Vietnamese, the rest of Latin Extended), Noto Sans Arabic Medium cut to the joined letters
(arabic_font.py) and Hindi's syllables (devanagari_font.py, which also keeps i18n/syllables/hi.tsv up to date).

Why: twoxy keeps no binaries in the repository (mkw-recomp, where these come from, keeps the TTFs in runtime/ui/fonts),
so the build makes them from Google Fonts' variable fonts at pinned commits, each checked by its SHA-256; the downloads
are kept in CACHE.

Usage: uv run tools/i18n/fonts.py OUT [--cache DIR]     (the launcher's CMakeLists.txt runs it)
"""

import argparse
import hashlib
import sys
import urllib.request
from pathlib import Path

from fontTools import subset
from fontTools.ttLib import TTFont
from fontTools.varLib import instancer

sys.path.insert(0, str(Path(__file__).resolve().parent))
import arabic_font  # noqa: E402
import devanagari_font  # noqa: E402

# google/fonts, the last change of ofl/roboto (27/04/2026); Roboto is SIL OFL 1.1 there
ROBOTO_COMMIT = "1c627bfa375fc51cf86fabeca4f6e08a95f0aa5c"
ROBOTO_URL = f"https://raw.githubusercontent.com/google/fonts/{ROBOTO_COMMIT}/ofl/roboto/Roboto%5Bwdth,wght%5D.ttf"
ROBOTO_SHA256 = "d7598e12c5dbef095ff8272cfc55da0250bd07fbdecbac8a530b9b277872a134"
# what menu_look.cpp asks of it: Latin, Latin Extended-A, Vietnamese's horned O and U, Cyrillic, Latin Extended
# Additional's Vietnamese letters, dashes and quotes
ROBOTO_UNICODES = [*range(0x20, 0x180), *range(0x1A0, 0x1B1), *range(0x400, 0x530), *range(0x1EA0, 0x1EFA)]
ROBOTO_UNICODES += [*range(0x2010, 0x2028)]


def fetch(url: str, sha256: str, path: Path) -> Path:
    if not path.is_file():
        path.parent.mkdir(parents=True, exist_ok=True)
        with urllib.request.urlopen(url, timeout=60) as r:
            path.write_bytes(r.read())
    if hashlib.sha256(path.read_bytes()).hexdigest() != sha256:
        sys.exit(f"{path}: not the pinned font (sha256 {sha256})")
    return path


def roboto(out_dir: Path, cache: Path) -> None:
    src = fetch(ROBOTO_URL, ROBOTO_SHA256, cache / "Roboto-VF.ttf")
    font = instancer.instantiateVariableFont(TTFont(src), {"wght": 500, "wdth": 100})
    opts = subset.Options()
    opts.layout_features = ["kern"]
    opts.name_IDs = ["*"]
    opts.notdef_outline = True
    sub = subset.Subsetter(opts)
    sub.populate(unicodes=ROBOTO_UNICODES)
    sub.subset(font)
    out = out_dir / "Roboto-Medium.ttf"
    font.save(out)
    print(f"{out}: {out.stat().st_size} bytes, {len(font.getGlyphOrder())} glyphs")


def main() -> int:
    ap = argparse.ArgumentParser(description=__doc__.split("\n\n")[0])
    ap.add_argument("out", type=Path)
    ap.add_argument("--cache", type=Path, help="where the downloaded fonts are kept (default: OUT/cache)")
    args = ap.parse_args()
    cache = args.cache or args.out / "cache"
    args.out.mkdir(parents=True, exist_ok=True)
    roboto(args.out, cache)
    arabic_font.main(args.out, cache)
    devanagari_font.main(args.out, cache)
    return 0


if __name__ == "__main__":
    sys.exit(main())
