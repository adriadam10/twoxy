# symbols

| File | What it is |
|---|---|
| `garigari_map.py` | Writes `recomp/games/smg2/MAP.txt` from Garigari's `config/SB4E01/symbols.txt` (SMG2 decompilation, CC0): every function start, named unless dtk only has a placeholder (`fn_XXXXXXXX`) |
| `runtime_addresses.py` | Lists every Mario Kart Wii PAL guest address the runtime names (registrations, `MKW_GADDR`, raw literals) with its SB4E01 counterpart by symbol name, from the Mario Kart Wii decomp's and Garigari's `symbols.txt` (both CC0): the table the runtime's move to SMG2 addresses starts from |
| `dol_match.py` | Matches functions and data between two DOLs linked from the same SDK (used by `runtime_addresses.py` with `--mkw-dol`/`--smg2-dol`): bytes with addresses masked, gaps between matched neighbours (an empty gap means the other game does not link the function), and data by the address the matched code loads |
