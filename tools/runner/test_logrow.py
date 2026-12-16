"""logrow on small logs shaped as the runtime writes them: the head, Aurora's adapter, the frametime lines.

Run: python3 -m unittest discover -s tools/runner
"""

import unittest

import logrow

HEAD = """\
[   0.015] [runtime] twoxy 780c453
[   0.015] [runtime] OS: Windows 11 (build 26100)
[   0.015] [runtime] CPU: AMD Ryzen 5 7535HS with Radeon Graphics, 12 threads, RAM 13723 MiB
[   0.107] [aurora] [1] [aurora::gpu] Graphics adapter information
[   0.107]   API: Vulkan
[   0.107]   Device: AMD Radeon 660M (RADV REMBRANDT) (IntegratedGPU)
[   0.107]   Driver: radv: Mesa 26.3.1-arch3.5
[   0.300] [gx] GX initialized, FIFO at 0x8077FA60 (base=0x80A780E0 size=0x00080000)
[   0.400] [gx] GXCopyDisp #1 to 0x90FFC180
"""


def window(frames: int, secs: float, low: float, o25: int) -> str:
    return (
        f"[  60.000] [perf] frametime: 60 s: {frames} frames in {secs} s, mean {frames / secs:.1f} fps, "
        f"1% low {low} fps, over 25 ms {o25}, 50 ms 1, 100 ms 0\n"
    )


class Row(unittest.TestCase):
    def test_head_and_exit_summary(self):
        r = logrow.row(
            HEAD + window(3542, 60.0, 28.2, 48) + "[  70.000] [perf] frametime: exit: 1216 frames in 21.1 s, "
            "mean 57.6 fps, 1% low 22.1 fps, over 25 ms 33, 50 ms 7, 100 ms 1\n"
        )
        self.assertEqual(r["version"], "780c453")
        self.assertEqual(r["os"], "Windows 11 (build 26100)")
        self.assertEqual((r["cpu"], r["threads"], r["ram_mib"]), ("AMD Ryzen 5 7535HS with Radeon Graphics", "12", "13723"))
        self.assertEqual((r["api"], r["driver"]), ("Vulkan", "radv: Mesa 26.3.1-arch3.5"))
        self.assertEqual(r["gpu"], "AMD Radeon 660M (RADV REMBRANDT) (IntegratedGPU)")
        self.assertEqual(r["reached"], "first_frame")
        self.assertEqual((r["frames_from"], r["fps_mean"], r["fps_low1"], r["over_100ms"]), ("exit", "57.6", "22.1", "1"))
        self.assertEqual(r["error"], "")

    def test_windows_without_exit_and_the_first_error(self):
        r = logrow.row(
            HEAD + window(3600, 60.0, 40.0, 10) + window(3000, 60.0, 20.0, 30)
            + "[ 130.000] [runtime] Runtime error: unmapped call target 0x80001234\n"
            + "[ 130.001] [runtime] Runtime error: the second one\n"
        )  # fmt: skip
        self.assertEqual((r["frames_from"], r["run_s"], r["fps_mean"]), ("2x60s", "120.0", "55.0"))
        self.assertEqual((r["fps_low1"], r["over_25ms"], r["over_50ms"]), ("20.0", "40", "2"))
        self.assertEqual(r["error"], "[runtime] Runtime error: unmapped call target 0x80001234")

    def test_empty_log(self):
        r = logrow.row("")
        self.assertTrue(all(v == "" for v in r.values()))


if __name__ == "__main__":
    unittest.main()
