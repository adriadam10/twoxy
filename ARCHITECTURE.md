# Architecture

twoxy is a static recompilation of Super Mario Galaxy 2 (`SB4E01`): the game's PowerPC code is translated to C++
once, ahead of time, and built into a native executable. Nothing interprets or JIT-compiles PowerPC at run time, and
the GPU is not emulated below the GX API: GX calls go to Aurora, which draws with WebGPU.

```mermaid
flowchart LR
    disc["SB4E01 disc<br/>(the user's)"] --> extract["dtk disc extract<br/>main.dol + files/"]
    extract --> translator["translator (C#)<br/>PowerPC → C++"]
    translator --> shards["generated C++ shards<br/>build/smg2/generated"]
    shards --> cmake["CMake + ccache + lld"]
    runtime["runtime/ (C++)<br/>OS, GX, audio, input, storage"] --> cmake
    aurora["Aurora + Dawn<br/>(WebGPU)"] --> cmake
    cmake --> exe["WiiCompiled<br/>reads files/ from the disc at run time"]
```

## From disc to executable

1. **Disc.** The user's `SB4E01` image is extracted (`dtk disc extract`): `sys/main.dol` and `files/`.
2. **Manifest.** `recomp/games/<game>/recomp.yml` names the DOL (with its hash), the memory layout, the small-data
   bases (`r13`/`r2`), the entry point and the function map (Garigari's symbols: about 50 000 named functions).
3. **Translation** (`recomp/translator`, C#). From the entry point the translator walks the call graph, seeded by the
   function map, and lifts each PowerPC function to a C++ function: integer, float and paired-single instructions,
   quantized loads and stores, jump tables. It also reads the runtime's sources for the functions they replace
   (`PPC_NATIVE_OVERRIDE`, `REGISTER_NATIVE_*`): a replaced function is not translated, and calls to it go through
   the function registry. Commands: `translate-recursive`, `emit-base-manifest`, `generate-data-init` (the DOL's
   data sections and `RuntimeConfig.h`) and `emit-build-shards` (a CMake list of the generated files). Output goes to
   `build/smg2/generated/`, never to git.
4. **Build** (`tools/build/build.sh`). CMake builds `runtime/` plus the generated shards into one executable, with
   ccache and lld; each translated shard takes about 2 GiB to compile, so their pool is bounded
   (`--translated-jobs`). `build/compile_commands.json` covers the hand-written runtime only, for clangd. A change to
   the runtime alone rebuilds in about a minute; a new or removed replacement needs the translation again.

## At run time

```mermaid
flowchart TB
    subgraph game["game thread (one host thread)"]
        direction TB
        fibers["guest threads as fibers<br/>main, JASAudioThread, JKRAram, loaders…"]
        sched["SelectThread (native)<br/>cooperative scheduler"]
        natives["natives: OS, GX, DVD, NAND,<br/>VI, AI/DSP, WPAD/Bluetooth"]
        fibers <--> sched
        fibers --> natives
    end
    natives -- "GX commands<br/>(ring buffer)" --> gxw["GX worker thread<br/>→ Aurora → WebGPU"]
    natives -- "AI DMA blocks" --> sdl["SDL3 audio output"]
    gxw --> window["SDL3 window / headless shots"]
    ctl["ctl thread<br/>(control FIFO)"] -. "press, point, shot, mem, speed" .-> natives
    remote["Wii Remote host threads<br/>(physical Remotes)"] -.-> natives
```

- **Memory.** Guest memory is one flat mapping (MEM1 at 0x80000000, MEM2 at 0x90000000); translated code reads and
  writes it big-endian through the runtime's helpers.
- **Calls.** Translated functions call each other directly when the target is known at translation time; calls
  through pointers (vtables, callbacks) and calls to replaced functions go through the function registry.
- **Guest threads are fibers** on the game's host thread. The scheduler is the game's own `OSThread` bookkeeping
  with a native `SelectThread`: a thread runs until it waits, sleeps or yields, then the highest-priority ready
  thread runs. There is no preemption: a higher-priority thread made ready by an interrupt runs at the next switch.
- **Interrupts** are taken at safe points of the game thread, not asynchronously: VI retraces, OS alarms, audio DMA
  and DSP replies are delivered from the scheduler's idle loop, at thread switches (DSP replies and the GX finish
  interrupt) and from the host's long waits (VI pacing, GX timing), on an isolated register file. `GXDrawDone`
  sleeps on the SDK's `FinishQueue` while another thread is ready, as on the console, so the GPU's time is the
  lower-priority threads' time (SMG2 loads a galaxy at priority 17, below the main thread).
- **Natives** replace the SDK functions that touch hardware (`runtime/src/hle`). Their addresses come from Garigari's
  map (`tools/symbols/check_natives.py` checks each one against it).
- **Graphics.** GX calls are recorded on the game thread into a ring buffer that the GX worker thread plays into
  Aurora, which draws with Vulkan, D3D12 or Metal through Dawn. J3D's display lists reach GX as BP/CP writes that the
  runtime resolves to guest textures (`gx_guest_write_hooks.cpp`).
- **Game clock.** VI, alarms, audio DMA and the emulated Remote follow one game clock (`game_clock.h`), which
  `TWOXY_SPEED` runs faster for tests.

### A frame

```mermaid
sequenceDiagram
    participant M as main thread (fiber)
    participant N as GX natives
    participant W as GX worker
    participant A as Aurora
    participant V as VI (retrace)
    M->>N: GXBegin / GXCallDisplayList / …
    N->>W: commands into the ring
    W->>A: draws
    M->>N: GXCopyDisp (EFB → XFB)
    N->>A: present
    V-->>M: retrace callback, VIWaitForRetrace returns
```

### Sound

SMG2 uses JAudio2 (JSystem), not AX: the game boots its own DSP micro-code, which the runtime implements in C++
(`jaudio_dsp.cpp`, from mpolizel/SMG2WiiRecomp, MIT).

```mermaid
sequenceDiagram
    participant AI as AI DMA (game clock)
    participant T as JASAudioThread (fiber)
    participant D as JAudio2 DSP (C++)
    participant S as SDL3 output
    AI->>T: DMA callback: block done
    T->>AI: AIInitDMA (next block)
    T->>D: frame: N subframes of 80 samples
    loop each subframe
        D-->>T: reply 0xF355FFnn + DSP interrupt (at the next thread switch)
        T->>D: next subframe's voices
    end
    AI->>S: the block's samples
```

The next DMA block completes only after the sound thread has queued it (`AIInitDMA`): blocks completed in a burst
would drain the driver's spare DSP frames, and `JASDriver::updateDSP` then kills playing channels.

### Input

The game's WPAD/KPAD drive a Wii Remote through an emulated Bluetooth controller (`runtime/src/hle/bluetooth`). Slot
1 holds an emulated Remote with a Nunchuk (`runtime/src/wiimote/wiimote_emu*.cpp`, from Dolphin's WiimoteEmu) unless a
physical Remote is paired: its reports are built from the keyboard and first gamepad (through Aurora's PAD), the
mouse or `ctl point` as the IR pointer, and `ctl press` / `TWOXY_PRESS` for scripted presses.

## Testing loop

Boot runs are cheap and read in one line; most questions are answered from the DOL first (`tools/symbols`).

```mermaid
flowchart LR
    q["question"] --> static["static: disasm.py, census.py,<br/>struct_offsets.py, check_natives.py"]
    static -- "not enough" --> run["launch.py NAME --why …<br/>(headless, time limit)"]
    run --> route["--route title|file, --stage GALAXY,<br/>--speed N, tools/save presets"]
    run --> live["while running: ctl.py (shot, mem, press),<br/>threads.py, gdb on func_XXXXXXXX"]
    run --> after["after: NAME.json, shots,<br/>wavinfo.py on NAME.wav"]
```

- **Deterministic input.** Presses pinned to frame numbers (`TWOXY_PRESS`, `--route`) reach the same screen at any
  `--speed`; `--stage` jumps the picked file to a galaxy; `tools/save` writes a save at a chosen point of the game.
- **Turbo.** `--speed 4` runs the game clock four times faster (about 4× on menus, 2× inside a galaxy on the
  development machine); sound is judged at `--speed 1`, since the turbo outruns the sound thread.
- **No frame replay yet.** There is no capture of GX commands replayed without the game (as mkw-recomp does for its
  renderer): a graphics question still costs a boot run.

## SMG2 specifics

- Code outside `main.dol`: the exception vectors the game copies to low memory, and the Home Menu module
  (`HomeButtonMenuWrapperRSO.rso`), translated prelinked at the address the game loads it in English. French and
  Spanish load it 0x40 or 0x80 higher: its translated code adds the distance (`rso_delta.h`) to the addresses it
  builds of itself, and its calls into itself are looked up at the prelinked address.
- Ultrawide (`[video] aspect`, `runtime/src/dynamic_aspect.cpp`): `MR::getScreenWidth` gives the camera its aspect,
  so its native widens the 3D (Hor+); the NW4R layouts have their own 608-unit projection
  (`MR::setupDrawForNW4RLayout`), widened by the same factor so menus and HUD keep their 16:9 shape in the middle.
- The runtime comes from Wiicompiled (a Mario Kart Wii recompilation); its replacements moved to SB4E01 addresses by
  symbol name, and the SDK structure offsets they read are checked against SB4E01's code
  (`tools/symbols/struct_offsets.py`).
