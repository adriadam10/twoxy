# tools/imagen

Reading a boot run's shots (`tools/runner`) and comparing them with a reference. Ported from
[mkw-recomp](https://github.com/adriadam10/mkw-recomp)'s `tools/imagen` (MIT, same author). References (console
captures) stay out of git.

| Script | What it does | Usage |
|---|---|---|
| `sheet.py` | A run's `frame_*.png` on one contact sheet, each labelled `black`, `flat` or `image`, with a line per shot | `uv run tools/imagen/sheet.py build/run/NAME [--out SHEET.png]` |
| `vsref.py` | A shot against its reference (an image, or a movie through ffmpeg: the best-matching frame): mean error, the error if sRGB were applied twice, both stacked | `uv run tools/imagen/vsref.py SHOT REF [--out SIDE.png]` |
| `dircmp.py` | Two folders of shots of the same frames (two runs): the error of each, median, worst ones stacked with their difference | `uv run tools/imagen/dircmp.py A B [--worst N] [--out DIR]` |
