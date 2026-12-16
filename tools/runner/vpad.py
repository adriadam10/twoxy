# /// script
# requires-python = ">=3.12"
# dependencies = ["evdev"]
# ///
"""A virtual Xbox 360 gamepad (Linux uinput) that presses its buttons at set seconds, to test the gamepad's way into
the emulated Wii Remote (runtime/src/wiimote/wiimote_emu_bindings.cpp) without a real one.

Why: a boot run is headless and the runtime then ignores gamepads on purpose (main.cpp: allowJoystickBackgroundEvents
is off without a window, so a pad on the desk cannot steer a test), so the presses only reach a game with its window:
run both inside a virtual KWin. Needs write access to /dev/uinput (the input group or a uaccess ACL).

Usage (the pad lives from the start until 5 s after the last press):
  uv run tools/runner/vpad.py 8:A 14:LB &
  job run pad7 kwin_wayland --virtual --no-lockscreen --xwayland --width 1280 --height 800 --exit-with-session \
      "python3 tools/runner/launch.py pad7 --window --seconds 26"
Buttons: A B X Y LB RB BACK START GUIDE LS RS (the sticks' clicks). Linux names the codes by position (BTN_X is NORTH):
if SDL does not know the pad, X and Y can swap; A, B, LB and RB are the same either way. A stick pushed all the way for
a while: LX+ LX- LY+ LY- RX+ RX- RY+ RY- with the seconds after a slash ("12:RX+/0.25"; Y- is up, as evdev counts).
"""

import sys
import time

from evdev import AbsInfo, UInput
from evdev import ecodes as e

BUTTONS = {"A": e.BTN_A, "B": e.BTN_B, "X": e.BTN_X, "Y": e.BTN_Y, "LB": e.BTN_TL, "RB": e.BTN_TR,
           "BACK": e.BTN_SELECT, "START": e.BTN_START, "GUIDE": e.BTN_MODE, "LS": e.BTN_THUMBL, "RS": e.BTN_THUMBR}
AXES = {"LX": e.ABS_X, "LY": e.ABS_Y, "RX": e.ABS_RX, "RY": e.ABS_RY}
HOLD = 0.25  # seconds each press is held: 15 frames


def parse(arg: str) -> tuple[float, str, float]:
    """"S:NAME[/SECS]" as (when, name, how long it is held)."""
    when, _, rest = arg.partition(":")
    name, _, secs = rest.partition("/")
    return float(when), name, float(secs) if secs else HOLD


def valid(name: str) -> bool:
    return name in BUTTONS or (name[:2] in AXES and name[2:] in ("+", "-"))


def main() -> None:
    plan = sorted(parse(arg) for arg in sys.argv[1:])
    if not all(valid(name) for _, name, _ in plan):
        sys.exit(f"vpad: buttons are {' '.join(BUTTONS)}; sticks {' '.join(a + s for a in AXES for s in '+-')}")
    stick = AbsInfo(0, -32768, 32767, 16, 128, 0)
    trigger = AbsInfo(0, 0, 255, 0, 0, 0)
    hat = AbsInfo(0, -1, 1, 0, 0, 0)
    caps = {e.EV_KEY: [*BUTTONS.values(), e.BTN_THUMBL, e.BTN_THUMBR],
            e.EV_ABS: [(e.ABS_X, stick), (e.ABS_Y, stick), (e.ABS_RX, stick), (e.ABS_RY, stick), (e.ABS_Z, trigger),
                       (e.ABS_RZ, trigger), (e.ABS_HAT0X, hat), (e.ABS_HAT0Y, hat)]}
    pad = UInput(caps, name="Microsoft X-Box 360 pad", vendor=0x045E, product=0x028E, version=0x110,
                 bustype=e.BUS_USB)
    start = time.time()
    for when, name, secs in plan:
        time.sleep(max(0.0, start + when - time.time()))
        kind, code, on = ((e.EV_KEY, BUTTONS[name], 1) if name in BUTTONS
                          else (e.EV_ABS, AXES[name[:2]], 32767 if name[2] == "+" else -32768))
        pad.write(kind, code, on)
        pad.syn()
        time.sleep(secs)
        pad.write(kind, code, 0)
        pad.syn()
        print(f"{time.time() - start:.1f}s {name}/{secs}", flush=True)
    time.sleep(5)
    pad.close()


if __name__ == "__main__":
    main()
