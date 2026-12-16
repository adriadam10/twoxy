# tools/runner

Boot runs of the translated game, read without opening their log. Ported from
[mkw-recomp](https://github.com/adriadam10/mkw-recomp)'s `tools/runner` (MIT, same author), reduced to what a boot
needs. A run's files go to `build/run/` (`TWOXY_RUN_DIR` moves it): `NAME.log`, `NAME.json`, the FIFO `NAME.ctl`, the
shots in `NAME/` and, with `--wav`, the sound in `NAME.wav`.

| File | What it does | Usage |
|---|---|---|
| `launch.py` | Starts `WiiCompiled --headless` with a time limit, the control FIFO, a shot every N frames and emulated Remote presses at set times (`3:A`) or at set frames (`f150:A`, `TWOXY_PRESS`: the same screen at any speed); `--speed N` runs the game N times faster (`TWOXY_SPEED`, ×4 measured on the title, ×6 ceiling at 8); `--point X,Y` aims the emulated Remote's IR pointer and `f3400:POINT:0.5:0.8` re-aims it at a frame (the file select screen needs it); `--stage GALAXY[:N]` sends the picked file into that stage (`TWOXY_STAGE`); both variables are always set, so the `[hacks]` of `Config.toml` (the launcher's Hacks tab) never reach a run, unless `--keep-hacks`; `--window` keeps the window (the mouse aims the Remote; away from the desktop, inside `kwin_wayland --virtual`: Xvfb has no DRI3, so Vulkan cannot present there and the run dies in 2 s, measured 16/12/2026; keys injected into the virtual KWin do not reach the game, neither `xdotool` through Xwayland nor `wtype`, so only the gamepad of `vpad.py` drives it there): with `--route file` (the presses from the title to file 1's start, `ROUTES` in the script) at `--speed 4`, file 1 is in its galaxy about 20 s after the first frame; `--route title` is A on the strap screen; prints how it ended (A at frame 150 passes the strap screen: the title by 6 s at speed 1); `--gdb FILE` runs it under `gdb -batch -x FILE` (breakpoints on `func_XXXXXXXX` or a native, then `run`); always at 480p (the 854x480 window of `UserData/Config.toml` at scale 1, `SDL_VIDEO_WAYLAND_SCALE_TO_DISPLAY=1`: the game renders 940x456) | `job run NAME python3 tools/runner/launch.py NAME [--seconds 60] [--speed 4] [--shot-every 600] [--press f150:A] [--why TEXT]` |
| `ctl.py` | A command to a running boot (`runtime/src/ctl.cpp`): `shot PATH`, `mem ADDR SIZE PATH`, `press BUTTON [FRAMES]`, `point X Y` / `point off` (the emulated Remote's IR pointer), `speed N`, `frame`, `exit`; `stop` ends it | `python3 tools/runner/ctl.py NAME shot build/run/NAME/now.png` |
| `threads.py` | The guest threads of a running boot from the OS's active thread list (through `ctl mem`): state, priority, the queue each waits on and its saved PC/LR, named from Garigari's `symbols.txt`; for a boot that hangs with frames still coming | `python3 tools/runner/threads.py NAME` |
| `vpad.py` | A virtual Xbox 360 gamepad (uinput) that presses buttons or pushes a stick (`12:RX+/0.25`) at set seconds; the runtime only reads gamepads with a window (headless ignores them on purpose), so the game runs with `--window` inside `kwin_wayland --virtual` | `uv run tools/runner/vpad.py 8:A 14:LB &` then the run, see its docstring |
| `report.py` | `NAME.json`: binary and commit, `TWOXY_*` variables, outcome, milestones reached and missing, last frame, shots, the sound's summary | (from `launch.py`) |
| `wavinfo.py` | A run's WAV (`launch.py --wav`, `TWOXY_AUDIO_WAV`) second by second: level of each channel, peak, clipped samples, biggest step, left/right likeness, or `--silences` each silent span at 0.1 s; adapted from [mpolizel/SMG2WiiRecomp](https://github.com/mpolizel/SMG2WiiRecomp)'s `tools/wavinfo.py` (MIT) | `python3 tools/runner/wavinfo.py build/run/NAME.wav [--every 5] [--silences]` |
| `logread.py` | The log as data: boot milestones (OS, DVD, GX, first frame, HOME menu RSO, Mii library, emulated Wii Remote connected), last `GXCopyDisp`, fatal lines, the end in one word | (from `report.py`) |
| `logrow.py` | A player's `console.log` as one row: build, OS, CPU, threads, RAM, graphics API, GPU, driver, the last boot milestone, the frame times (the `frametime: exit` summary, or the `frametime: 60 s` windows added up when the game did not close normally) and the first fatal line; for performance issues and a census of many logs; from mkw-recomp's `tools/github/logrow.py` (MIT, same author) | `python3 tools/runner/logrow.py [--json] LOG...` |
| `paths.py` | Where each run's files live | |
| `test_logread.py`, `test_logrow.py` | Tests of `logread.py` and `logrow.py` | `python3 -m unittest discover -s tools/runner` |

The outcome is one of: `exit`, `fatal`, `crashed`, `killed_timeout` (the normal end of a timed boot), `killed_oom`,
`stopped`, `running`.

`launch.py` passes the environment through, so the runtime's debug variables work on a run:
`TWOXY_BUTTON_ICONS=keyboard|xbox|playstation|nintendo|wii` forces the button icons over `Config.toml`'s, and
`TWOXY_KEYBOARD=1` turns the keyboard on with the starting keys for that run without saving it;
`TWOXY_JAUDIO_VOICES=1` logs each JAudio2 voice as it starts and ends (a voice "finished" with samples left was cut by
the driver) and every poll that completed more than one AI DMA block. Sound is judged at `--speed 1`: with the turbo
the host does not keep up with the audio thread and the driver cuts channels the console would not.
