# runtime

The native runtime (C++) that the translated game links against: it stands in for the Wii. Inherited from
Wiicompiled; the Mario Kart Wii parts are being removed (`hle/` overrides keyed to its addresses, Retro Rewind,
motion tricks).

| Folder | What it is |
|---|---|
| `src/` | Entry point (`main.cpp`), the control FIFO, periodic shots and presses at set frames of a boot run (`ctl.cpp`, `TWOXY_CTL`, `TWOXY_SHOT_DIR`, `TWOXY_PRESS`), the game clock and its turbo speed (`game_clock.cpp`, `TWOXY_SPEED`), guest memory (`memory.cpp`, `guest_flat_memory*.cpp`), PowerPC helpers (`ppc_*.cpp`, `fpu_helpers.cpp`), the ABI bridge between translated and host code, audio backend, input, settings overlay, the window icon from the logo (`app_icon.cpp`), `--gpu-report` (`gpu_report.cpp`: the GPU Dawn would take for each graphics API, for the launcher) |
| `src/hle/` | Host versions of SDK functions (OS and its RSO linker, GX, DVD, NAND, VI, the DSP with AX and JAudio2 micro-codes, WPAD/KPAD), registered at guest addresses with `REGISTER_NATIVE_FUNCTION` / `PPC_NATIVE_OVERRIDE` |
| `src/game/` | Natives on the game's own code for testing: the stage jump (`stage_jump.cpp`, `TWOXY_STAGE`) |
| `src/glyphs/` | The button icons of the game's texts for the device in use: keys, mouse buttons, or the gamepad's own buttons (`include/glyphs.h`, `[controller] button_icons`) |
| `src/platform/` | OS-specific code (Linux, Windows, macOS) |
| `src/wiimote/` | Wii Remotes behind the emulated Bluetooth controller: physical ones passed through (`wiimote_host.cpp`), and an emulated Remote with a Nunchuk and an IR pointer (`TWOXY_POINT`, `ctl point`) on slot 1 when no physical one is there (`wiimote_emu*.cpp`, ported from Dolphin: slots, input, the gamepad mapping of `include/remote_mapping.h`, the simulated shake, pointer, reports and memory; the parts are listed in `wiimote_emu_remote.h`) |
| `src/product/` | Per-product startup (Mario Kart Wii, Retro Rewind) |
| `include/` | Headers; `guest_abi/` holds the guest address tables, `isa/` the PowerPC semantics |
| `game/` | Per-game runtime values (region, config) |
| `tests/` | Host-platform and PowerPC semantics tests (`-DMKW_PLATFORM_TESTS_ONLY=ON`) |
| `cmake/` | Build helpers (prebuilt Aurora, PGO) and stand-ins for generated tables not yet produced (`guest_symbol_table_stub.cpp`, `rso_prelink_stub.cpp`) |
| `third_party/` | Vendored libraries (see `THIRD-PARTY-NOTICES.md`) |
| `assets/` | Files the runtime installs: CA certificates, DSP coefficients, a Vulkan pipeline cache, an empty Wii NAND skeleton |
| `resources/`, `pgo/` | Icons and a PGO profile (Mario Kart Wii's) |
