# launcher/src/shim

Stand-ins for mkw-recomp's runtime headers the copied launcher sources call, kept small and grown as each page
comes in.

| File | What it is |
|---|---|
| `rt_log.h`, `rt_log.cpp` | `rt_log(fmt, ...)`: a line with its time to stderr and, after `rt_log_open`, to a file |
| `launcher_plat.h`, `launcher_plat.cpp` | `platform/platform.h`'s calls on `std::filesystem` and SDL3: `plat_file_exists`, `plat_exe_dir`, `plat_file_read` |
| `launcher_text.h`, `launcher_text.cpp` | `ui_text.h`'s `menu_text(id)`: the English strings by id, `menu_lang()` |
