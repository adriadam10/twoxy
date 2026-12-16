# tools/runner

Boot runs of the translated game, read without opening their log. Ported from
[mkw-recomp](https://github.com/adriadam10/mkw-recomp)'s `tools/runner` (MIT, same author), reduced to what a boot
needs. A run's files go to `build/run/` (`TWOXY_RUN_DIR` moves it): `NAME.log`, `NAME.json`, the FIFO `NAME.ctl`, the
shots in `NAME/` and, with `--wav`, the sound in `NAME.wav`.

| File | What it does | Usage |
|---|---|---|
| `launch.py` | Starts `WiiCompiled --headless` with a time limit, the control FIFO, a shot every N frames and emulated Remote presses at set times; prints how it ended (A at 3 s passes the strap screen: the title by 6 s) | `job run NAME python3 tools/runner/launch.py NAME [--seconds 60] [--shot-every 600] [--press 3:A] [--why TEXT]` |
| `ctl.py` | A command to a running boot (`runtime/src/ctl.cpp`): `shot PATH`, `mem ADDR SIZE PATH`, `press BUTTON [FRAMES]`, `frame`, `exit`; `stop` ends it | `python3 tools/runner/ctl.py NAME shot build/run/NAME/now.png` |
| `report.py` | `NAME.json`: binary and commit, `TWOXY_*` variables, outcome, milestones reached and missing, last frame, shots, the sound's summary | (from `launch.py`) |
| `wavinfo.py` | A run's WAV (`launch.py --wav`, `TWOXY_AUDIO_WAV`) second by second: level of each channel, peak, clipped samples, biggest step, left/right likeness; adapted from [mpolizel/SMG2WiiRecomp](https://github.com/mpolizel/SMG2WiiRecomp)'s `tools/wavinfo.py` (MIT) | `python3 tools/runner/wavinfo.py build/run/NAME.wav [--every 5]` |
| `logread.py` | The log as data: boot milestones (OS, DVD, GX, first frame, HOME menu RSO, Mii library, emulated Wii Remote connected), last `GXCopyDisp`, fatal lines, the end in one word | (from `report.py`) |
| `paths.py` | Where each run's files live | |
| `test_logread.py` | Tests of `logread.py` | `python3 -m unittest discover -s tools/runner` |

The outcome is one of: `exit`, `fatal`, `crashed`, `killed_timeout` (the normal end of a timed boot), `killed_oom`,
`stopped`, `running`.
