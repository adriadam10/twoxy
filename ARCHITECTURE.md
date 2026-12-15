# Architecture

## From disc to executable

1. **Disc.** The user's `SB4E01` image is extracted (`dtk disc extract`): `sys/main.dol` and `files/`.
2. **Manifest.** `recomp/games/<game>/recomp.yml` names the DOL (with its hash), the memory layout, the small-data
   bases (`r13`/`r2`), the entry point and the function map.
3. **Translation** (`recomp/translator`, C#). From the entry point the translator walks the call graph, seeded by the
   function map, and lifts each PowerPC function to a C++ function: integer, float and paired-single instructions,
   quantized loads and stores, jump tables. Commands: `translate-recursive`, `emit-base-manifest`,
   `generate-data-init` (the DOL's data sections and `RuntimeConfig.h`) and `emit-build-shards` (a CMake list of the
   generated files). Output goes to `generated/`, never to git.
4. **Build.** CMake builds `runtime/` plus the generated shards into one executable; Aurora is built from
   `third_party/aurora` with Dawn.

## At runtime

- Guest memory is one flat mapping (MEM1 at 0x80000000, MEM2 at 0x90000000); translated code reads and writes it
  big-endian through the runtime's helpers.
- Translated functions call each other directly. SDK functions that touch hardware (OS threads and interrupts, GX,
  DVD, NAND, VI, AX, WPAD) are replaced by host code registered at their guest address (`runtime/src/hle`).
- GX calls are translated to Aurora (WebGPU), which draws with Vulkan, D3D12 or Metal; SDL3 owns the window, input
  and audio output.

## SMG2 specifics

- Code outside `main.dol`: the exception vectors the game copies to low memory, and the Home Menu module
  (`HomeButtonMenuWrapperRSO.rso`), linked into the heap at boot.
- The runtime's overrides were written against Mario Kart Wii's addresses; they move to SB4E01 by symbol name, with
  the SMG2 decompilation's symbol map.
