#!/usr/bin/env python3
"""A boot run of the translated game: headless, with a wall-clock limit, its control FIFO and a shot every N frames,
and NAME.json at the end saying how it ended (report.py), so a boot is read in one line instead of its log.

Why: a boot run costs a minute and its log is hundreds of lines; the milestones, the end and the screens it reached
are what decides the next step (dev projects: herramientas-mkw). Reduced from mkw-recomp's tools/runner/launch.py
(MIT, same author): no perf, A/B nor input scripts.

Usage (heavy: under job, one run at a time):
  job run boot13 python3 tools/runner/launch.py boot13 --seconds 60 --why "what is expected and what each side means"
  python3 tools/runner/ctl.py boot13 shot build/run/boot13/now.png   # while it runs
  ... launch.py boot14 --press 3:A                # A at 3 s passes the strap screen: the title by 6 s
  ... launch.py boot19 --wav                       # the sound to build/run/boot19.wav, summed up in NAME.json
  ... launch.py boot30 --speed 4 --press f150:A    # the game 4 times faster (TWOXY_SPEED); A at frame 150
  ... launch.py boot31 --stage RedBlueExGalaxy:1   # the picked file enters that galaxy and scenario (TWOXY_STAGE)
  ... launch.py boot32 --route file --speed 4      # file 1 played from the title: the presses of ROUTES
"""

from __future__ import annotations

import argparse
import os
import signal
import subprocess
import sys
import threading
import time
from pathlib import Path

import ctl
import report
from paths import NATIVE, Run

# Frame-pinned presses (GXCopyDisp numbers, the same at any --speed) from the boot to a screen.
ROUTES = {
    # A on the strap screen: the title.
    "title": ["f150:A"],
    # Title, file select, file 1 aimed and picked, its start: the prologue, or the --stage galaxy about 20 s after
    # the first frame at --speed 4 (needs file 1 in the NAND: tools/save).
    "file": ["f150:A", "f900:A", "f900:B", "f1300:A", "f1300:B", "f1700:POINT:-0.47:0.24", "f3100:A",
             "f3400:POINT:0.5:0.8", "f3700:A"],
}


def press_at(run: Run, specs: list[str], started: float, proc: subprocess.Popen) -> None:
    """Each SECONDS:BUTTON[:FRAMES] sent to the run's FIFO at its wall-clock time, while the game runs."""
    plan = []
    for spec in specs:
        when, button, *frames = spec.split(":")
        plan.append((float(when), button, frames[0] if frames else "6"))
    for when, button, frames in sorted(plan):
        delay = started + when - time.time()
        if delay > 0:
            time.sleep(delay)
        if proc.poll() is not None:
            return
        try:
            ctl.send_raw(run, f"press {button} {frames}")
        except (ctl.NotRunning, OSError) as e:
            print(f"launch: press {button} at {when:g} s: {e}", file=sys.stderr)


def main() -> int:
    ap = argparse.ArgumentParser(description=__doc__.split("\n\n")[0])
    ap.add_argument("name")
    ap.add_argument("--seconds", type=float, default=60, help="wall-clock limit (60)")
    ap.add_argument("--shot-every", type=int, default=600, help="a shot every N frames, 0 for none (600: 10 s at 60)")
    ap.add_argument("--why", default="", help="what the run is expected to show, written before it starts")
    ap.add_argument(
        "--press",
        action="append",
        default=[],
        metavar="[f]WHEN:BUTTON[:FRAMES]",
        help="press an emulated Remote button WHEN seconds after the start (ctl press), or at GXCopyDisp number WHEN "
        "with f (TWOXY_PRESS: the same screen at any --speed), repeatable",
    )
    ap.add_argument("--route", choices=sorted(ROUTES), help="the presses to a screen (ROUTES), before any --press")
    ap.add_argument("--wav", action="store_true", help="record the sound to build/run/NAME.wav (TWOXY_AUDIO_WAV)")
    ap.add_argument("--speed", type=int, default=1, help="turbo: the game N times faster, 1..16 (TWOXY_SPEED)")
    ap.add_argument("--point", metavar="X,Y", help="aim the emulated Remote at a screen point from the start, -1..1 "
                    "with +x right and +y down (TWOXY_POINT; the file select screen needs it)")
    ap.add_argument("--stage", help="GALAXY[:SCENARIO]: the file picked on the file select screen enters it "
                    "(TWOXY_STAGE; without SCENARIO, its star select screen)")
    ap.add_argument("--window", action="store_true", help="with its window, sound and dialogs (no --headless): the "
                    "mouse as the pointer; on a spare X server, DISPLAY=:99 SDL_VIDEODRIVER=x11")
    ap.add_argument("--binary", default=str(NATIVE / "WiiCompiled"))
    ap.add_argument("--gdb", help="run the binary under `gdb -batch -x GDB` (its breakpoints, then `run`); the "
                    "game's call chain is the host's (func_XXXXXXXX)")
    ap.add_argument("--keep-hacks", action="store_true", help="leave TWOXY_SPEED and TWOXY_STAGE unset: Config.toml's "
                    "[hacks] (the launcher's Hacks tab) apply, and --speed and --stage do not")
    ap.add_argument("--force", action="store_true", help="replace the files of a previous run with this name")
    a = ap.parse_args()
    if a.route:
        a.press = ROUTES[a.route] + a.press

    run = Run(a.name)
    run.dir.mkdir(parents=True, exist_ok=True)
    if run.log.exists() and not a.force:
        print(f"launch: {run.log} exists; another name, or --force", file=sys.stderr)
        return 2
    for p in (run.log, run.json, run.stopped, run.fifo, run.wav):
        p.unlink(missing_ok=True)
    if run.shots.is_dir():
        for p in run.shots.glob("*.png"):
            p.unlink()

    env = dict(os.environ)
    env["TWOXY_CTL"] = str(run.fifo)
    # 480p: without it the desktop's scale (1.25 here) turns the 854x480 window into a 1068x600 surface.
    env.setdefault("SDL_VIDEO_WAYLAND_SCALE_TO_DISPLAY", "1")
    if a.shot_every:
        run.shots.mkdir(exist_ok=True)
        env["TWOXY_SHOT_DIR"] = str(run.shots)
        env["TWOXY_SHOT_EVERY"] = str(a.shot_every)
    if a.wav:
        env["TWOXY_AUDIO_WAV"] = str(run.wav)
    # Always set, so the [hacks] a player left in Config.toml (the launcher's Hacks tab) never reach a test run,
    # unless --keep-hacks asks for exactly that.
    if not a.keep_hacks:
        env["TWOXY_SPEED"] = str(a.speed)
        env["TWOXY_STAGE"] = a.stage or ""
    if a.point:
        env["TWOXY_POINT"] = a.point
    at_frame = [p[1:] for p in a.press if p.startswith("f")]
    if at_frame:
        env["TWOXY_PRESS"] = ",".join(at_frame)
    at_second = [p for p in a.press if not p.startswith("f")]
    started = time.time()
    meta = {
        "name": a.name,
        "why": a.why,
        "binary": report.binary(Path(a.binary)),
        "env": {k: v for k, v in sorted(env.items()) if k.startswith("TWOXY_")},
        "seconds": a.seconds,
        "started": time.strftime("%F %T", time.localtime(started)),
        "started_unix": started,
    }
    report.write(run, meta, outcome="running")
    print(f"launch: {a.name} for {a.seconds:g} s, log {run.log}", flush=True)

    with run.log.open("wb") as log:
        args = [a.binary] if a.window else [a.binary, "--headless"]
        if a.gdb:
            args = ["gdb", "-batch", "-x", str(Path(a.gdb).resolve()), "--args", *args]
        proc = subprocess.Popen(args, cwd=NATIVE, env=env, stdout=log, stderr=subprocess.STDOUT,
                                stdin=subprocess.DEVNULL, start_new_session=True)
        timed_out = False
        presses = threading.Thread(target=press_at, args=(run, at_second, started, proc), daemon=True)
        presses.start()
        try:
            rc = proc.wait(timeout=a.seconds)
        except subprocess.TimeoutExpired:
            timed_out = True
            os.killpg(proc.pid, signal.SIGTERM)
            try:
                rc = proc.wait(timeout=10)
            except subprocess.TimeoutExpired:
                os.killpg(proc.pid, signal.SIGKILL)
                rc = proc.wait()
        except KeyboardInterrupt:
            os.killpg(proc.pid, signal.SIGTERM)
            rc = proc.wait()
    time.sleep(0.5)   # a shot mapped in the last frame still lands
    sig = -rc if rc < 0 else None
    doc = report.write(run, meta, rc=rc, signal=sig, timed_out=timed_out, ended=time.time())
    print("\n".join(report.lines(doc)))
    return 0 if doc["outcome"] in ("exit", "killed_timeout", "stopped") else 1


if __name__ == "__main__":
    sys.exit(main())
