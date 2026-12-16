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
Buttons: A B X Y LB RB BACK START GUIDE. Linux names the codes by position (BTN_X is NORTH): if SDL does not know the
pad, X and Y can swap; A, B, LB and RB are the same either way.
"""

import sys
import time

from evdev import AbsInfo, UInput
from evdev import ecodes as e

BUTTONS = {"A": e.BTN_A, "B": e.BTN_B, "X": e.BTN_X, "Y": e.BTN_Y, "LB": e.BTN_TL, "RB": e.BTN_TR,
           "BACK": e.BTN_SELECT, "START": e.BTN_START, "GUIDE": e.BTN_MODE}
HOLD = 0.25  # seconds each press is held: 15 frames


def main() -> None:
    plan = sorted((float(when), button) for when, _, button in (arg.partition(":") for arg in sys.argv[1:]))
    if any(button not in BUTTONS for _, button in plan):
        sys.exit(f"vpad: buttons are {' '.join(BUTTONS)}")
    stick = AbsInfo(0, -32768, 32767, 16, 128, 0)
    trigger = AbsInfo(0, 0, 255, 0, 0, 0)
    hat = AbsInfo(0, -1, 1, 0, 0, 0)
    caps = {e.EV_KEY: [*BUTTONS.values(), e.BTN_THUMBL, e.BTN_THUMBR],
            e.EV_ABS: [(e.ABS_X, stick), (e.ABS_Y, stick), (e.ABS_RX, stick), (e.ABS_RY, stick), (e.ABS_Z, trigger),
                       (e.ABS_RZ, trigger), (e.ABS_HAT0X, hat), (e.ABS_HAT0Y, hat)]}
    pad = UInput(caps, name="Microsoft X-Box 360 pad", vendor=0x045E, product=0x028E, version=0x110,
                 bustype=e.BUS_USB)
    start = time.time()
    for when, button in plan:
        time.sleep(max(0.0, start + when - time.time()))
        pad.write(e.EV_KEY, BUTTONS[button], 1)
        pad.syn()
        time.sleep(HOLD)
        pad.write(e.EV_KEY, BUTTONS[button], 0)
        pad.syn()
        print(f"{time.time() - start:.1f}s {button}", flush=True)
    time.sleep(5)
    pad.close()


if __name__ == "__main__":
    main()
