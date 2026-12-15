# symbols

| File | What it is |
|---|---|
| `garigari_map.py` | Writes `recomp/games/smg2/MAP.txt` from Garigari's `config/SB4E01/symbols.txt` (SMG2 decompilation, CC0): every function start, named unless dtk only has a placeholder (`fn_XXXXXXXX`) |
| `runtime_addresses.py` | Lists every Mario Kart Wii PAL guest address the runtime names (registrations, `MKW_GADDR`, raw literals) with its SB4E01 counterpart by symbol name, from the Mario Kart Wii decomp's and Garigari's `symbols.txt` (both CC0): the table the runtime's move to SMG2 addresses starts from |
| `dol_match.py` | Matches functions and data between two DOLs linked from the same SDK (used by `runtime_addresses.py` with `--mkw-dol`/`--smg2-dol`): bytes with addresses masked, gaps between matched neighbours (an empty gap means the other game does not link the function), and data by the address the matched code loads |
| `apply_runtime_addresses.py` | Rewrites the runtime's Mario Kart Wii addresses to SB4E01 from the `runtime_addresses.py` table: mapped ones in place, registrations of functions SMG2 does not link removed; without `--apply`, a dry run |
| `gx_fatal_stubs.py` | Writes `runtime/src/hle/gx/gx_fatal_stubs.cpp`: a stub that stops with the function's name for every SB4E01 GX function (the `RVL_SDK/gx/` units of Garigari's `splits.txt`) the runtime does not implement |
