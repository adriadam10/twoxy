# tools/i18n

The launcher's languages, from mkw-recomp's `tools/i18n` (MIT): the catalogs in `i18n/ui/` and the fonts the build
makes for them.

| File | What it is |
|---|---|
| `catalog.py` | `i18n/ui/twoxy.pot` and its `.po` files: `update` after editing the template, `status`, `gen DIR` (the C the launcher compiles; a translation whose printf conversions differ from the English's is shown in English), `seed DIR` (empty entries from another project's catalogs where the English is the same), `fill LANG TSV` (a translator's `UI_ID<TAB>text` lines) |
| `fonts.py` | Roboto Medium, Noto Sans Arabic and Hindi's syllables into a build folder (`uv run`, the launcher's CMake runs it) |
| `arabic.py`, `arabic_font.py` | Arabic letters joined for ImGui (its marks dropped: the font has none), and their font |
| `devanagari.py`, `devanagari_font.py` | Hindi's syllables as private-use characters (`i18n/syllables/hi.tsv`), and their font |
