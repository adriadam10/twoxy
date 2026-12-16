"""logread on small logs shaped as the runtime writes them: milestones, last frame, the end in one word.

Run: python3 -m unittest discover -s tools/runner
"""

import tempfile
import unittest
from pathlib import Path

import logread

BOOT = """\
[OSReport] << RVL_SDK - OS \trelease build: Dec 11 2009 15:58:32 (0x4302_145) >>
[dvd] disc index: 3940 disc file(s), 0 overlay registration(s) from 0 root(s)
[gx] GX initialized, FIFO at 0x8077FA60 (base=0x80A780E0 size=0x00080000)
[gx] GXCopyDisp #1 to 0x90FFC180
[memory] AccessViolation ctx=0x1 pc=0x80504fc0 addr=0xffff6610 len=4 reason=no mapped region
[gx] GXCopyDisp #600 to 0x90FFC180
[ctl] frame 834
"""


def facts(text: str) -> logread.LogFacts:
    with tempfile.TemporaryDirectory() as d:
        p = Path(d) / "run.log"
        p.write_text(text)
        return logread.read(p)


class LogreadTest(unittest.TestCase):
    def test_timed_boot(self) -> None:
        f = facts(BOOT)
        self.assertEqual(list(f.milestones), ["os_init", "dvd", "gx_init", "first_frame"])
        self.assertEqual(f.last_frame, 834)
        self.assertEqual(f.warning_count, 1)
        self.assertEqual(logread.outcome(f, signal=None, timed_out=True, stopped=False), "killed_timeout")

    def test_fatal_wins(self) -> None:
        f = facts(BOOT + "[gx] This graphics call has no Aurora implementation bound to it yet, so the\n")
        self.assertEqual(logread.outcome(f, signal=None, timed_out=True, stopped=False), "fatal")

    def test_ctl_exit(self) -> None:
        f = facts(BOOT + "[ctl] exit at frame 900\n")
        self.assertEqual(logread.outcome(f, signal=None, timed_out=False, stopped=False), "exit")

    def test_silent_end(self) -> None:
        self.assertEqual(logread.outcome(facts(BOOT), signal=None, timed_out=False, stopped=False), "crashed")
        self.assertEqual(logread.outcome(facts(BOOT), signal=9, timed_out=False, stopped=False), "killed_oom")


if __name__ == "__main__":
    unittest.main()
