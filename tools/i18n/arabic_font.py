"""The launcher's Arabic font: Noto Sans Arabic cut to the letters arabic.py writes.

Copied from mkw-recomp (tools/i18n/arabic_font.py, MIT, Copyright (c) 2026 Adrià), writing into a folder of the build
(twoxy keeps no fonts in the repository) and only the Medium weight the launcher draws with.

Why: neither Bubblegum Sans nor Roboto have Arabic. The launcher embeds NotoSansArabic-Medium.ttf, a static instance
of Google Fonts' variable Noto Sans Arabic (SIL OFL 1.1, launcher/third_party/fonts/LICENSE-NotoSansArabic.txt) at a
pinned commit, cut to the joined forms of Arabic Presentation Forms-B and Arabic punctuation: no shaping tables, as
arabic.py has already joined the letters.

Usage: fonts.py runs it (main(out, cache)).
"""

import hashlib
import sys
import urllib.request
from pathlib import Path

from fontTools import subset
from fontTools.ttLib import TTFont
from fontTools.varLib import instancer

ROOT = Path(__file__).resolve().parents[2]
COMMIT = "8b0a1d0f5983c89bc2b93f1b5fb55f9e252744b5"  # google/fonts, the last change of ofl/notosansarabic (25/11/2026)
URL = f"https://raw.githubusercontent.com/google/fonts/{COMMIT}/ofl/notosansarabic/NotoSansArabic%5Bwdth,wght%5D.ttf"
SHA256 = "63111b5b2e074dd48cc67692e0a2726d86ee94c1c37fe8598257b7b4e87e869e"
# the joined letters and lam-alef ligatures, the Arabic comma, semicolon, question mark and percent sign
UNICODES = [*range(0xFE70, 0xFEFD), 0x060C, 0x061B, 0x061F, 0x066A, 0x0640]
WEIGHTS = {"Medium": 500}


def source(cache: Path) -> Path:
    path = cache / "NotoSansArabic-VF.ttf"
    if not path.is_file():
        path.parent.mkdir(parents=True, exist_ok=True)
        with urllib.request.urlopen(URL, timeout=60) as r:
            path.write_bytes(r.read())
    if hashlib.sha256(path.read_bytes()).hexdigest() != SHA256:
        sys.exit(f"{path}: not the pinned Noto Sans Arabic (sha256 {SHA256})")
    return path


def main(out_dir: Path, cache: Path) -> int:
    src = source(cache)
    for name, weight in WEIGHTS.items():
        font = instancer.instantiateVariableFont(TTFont(src), {"wght": weight, "wdth": 100})
        opts = subset.Options()
        opts.layout_features = []
        opts.name_IDs = ["*"]
        opts.notdef_outline = True
        sub = subset.Subsetter(opts)
        sub.populate(unicodes=UNICODES)
        sub.subset(font)
        out = out_dir / f"NotoSansArabic-{name}.ttf"
        font.save(out)
        print(f"{out}: {out.stat().st_size} bytes, {len(font.getGlyphOrder())} glyphs")
    return 0
