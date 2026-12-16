# tools/imagen

Reading a boot run's shots (`tools/runner`) and comparing them with a reference. Ported from
[mkw-recomp](https://github.com/adriadam10/mkw-recomp)'s `tools/imagen` (MIT, same author). References (console
captures, Dolphin dumps) stay out of git.

| Script | What it does | Usage |
|---|---|---|
| `sheet.py` | A run's `frame_*.png` on one contact sheet, each labelled `black`, `flat` or `image`, with a line per shot | `uv run tools/imagen/sheet.py build/run/NAME [--out SHEET.png]` |
| `vsref.py` | A shot against its reference (an image, or a movie through ffmpeg: the best-matching frame): mean error, the error if sRGB were applied twice, both stacked | `uv run tools/imagen/vsref.py SHOT REF [--out SIDE.png]` |
| `dolphin_ref.sh` | A reference in Dolphin (a tool outside the runtime) at 1x: lossless RGB frame dump of the raw 640x456 XFB and the DSP's audio, Remote + Nunchuk through a named pipe, in a virtual KWin; a video from the internet only says what is on screen, this one also judges colour | `tools/imagen/dolphin_ref.sh NAME SECONDS "12:PRESS A" "13:RELEASE A"` → `build/ref/NAME.avi`, `NAME_dsp.wav` |
| `dolphin_stage.py` | Dolphin's `TWOXY_STAGE`: a game patch (`GameSettings/SB4E01.ini`) that makes a new file enter `Galaxy:N` instead of the prologue, the branch of `requestChangeStageAfterFileSelect` rewritten as `stage_jump.cpp` does it; `dolphin_ref.sh` applies it with `DOLPHIN_STAGE` | `DOLPHIN_STAGE=IslandFleetGalaxy:1 tools/imagen/dolphin_ref.sh NAME SECONDS ...` (the prologue's route to a new file 1) |
| `dircmp.py` | Two folders of shots of the same frames (two runs): the error of each, median, worst ones stacked with their difference | `uv run tools/imagen/dircmp.py A B [--worst N] [--out DIR]` |
