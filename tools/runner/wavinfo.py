#!/usr/bin/env python3
"""What a boot's 16-bit WAV (TWOXY_AUDIO_WAV, launch.py --wav) holds, second by second: each channel's level, the
peak, clipped samples, the biggest step between samples and how alike left and right are; and a summary for NAME.json.

Why: to check the sound without hearing it (dev projects: audio/jaudio). Adapted from mpolizel/SMG2WiiRecomp's
tools/wavinfo.py (MIT): the same measures, as functions, with silence and the summary added.

Usage:
  python3 tools/runner/wavinfo.py build/run/boot19.wav [--every 5] [--silences]
"""

from __future__ import annotations

import argparse
import array
import itertools
import math
import struct
import sys
from pathlib import Path

SILENT_RMS = 8   # below this a second counts as silence (16-bit full scale is 32767)


def read(path: Path) -> tuple[int, int, array.array]:
    """(rate, channels, interleaved samples) of a 16-bit PCM WAV, header sizes not trusted (a killed run)."""
    data = path.read_bytes()
    channels = struct.unpack_from("<H", data, 22)[0]
    rate = struct.unpack_from("<I", data, 24)[0]
    at = data.index(b"data") + 8
    frame = 2 * channels
    samples = array.array("h", data[at:at + (len(data) - at) // frame * frame])
    if sys.byteorder != "little":
        samples.byteswap()
    return rate, channels, samples


def seconds(rate: int, channels: int, samples: array.array, every: int = 1) -> list[dict]:
    """One row per `every` seconds of a stereo file."""
    rows = []
    per = rate * channels
    for t in range(0, len(samples) // per, every):
        chunk = samples[t * per:(t + 1) * per]
        left, right = chunk[0::2], chunk[1::2]
        rms = [math.sqrt(sum(x * x for x in c) / len(c)) for c in (left, right)]
        rows.append({
            "s": t,
            "rms_l": round(rms[0]),
            "rms_r": round(rms[1]),
            "peak": max(map(abs, chunk)),
            "clipped": sum(abs(x) >= 32767 for x in chunk),
            "step": max((abs(a - b) for a, b in itertools.pairwise(left)), default=0),
            "lr": round(sum(a * b for a, b in zip(left, right)) / (rms[0] * rms[1] * len(left) or 1), 2),
        })
    return rows


def silences(rate: int, channels: int, samples: array.array, window: float = 0.1, floor: int = 50) -> list[tuple]:
    """(start, end) in seconds of each run of `window`-long chunks whose peak stays under `floor`."""
    per = max(1, int(rate * window)) * channels
    spans: list[tuple] = []
    start = None
    for k in range(len(samples) // per + 1):
        chunk = samples[k * per:(k + 1) * per]
        quiet = not chunk or max(map(abs, chunk)) < floor
        if quiet and start is None:
            start = k
        elif not quiet and start is not None:
            spans.append((round(start * window, 1), round(k * window, 1)))
            start = None
    if start is not None:
        spans.append((round(start * window, 1), round(len(samples) / per * window, 1)))
    return spans


def summary(path: Path) -> dict:
    """For NAME.json: length, seconds with sound, first second with sound, peak and clipped samples."""
    rate, channels, samples = read(path)
    rows = seconds(rate, channels, samples) if channels == 2 else []
    loud = [r["s"] for r in rows if max(r["rms_l"], r["rms_r"]) >= SILENT_RMS]
    return {
        "rate": rate,
        "channels": channels,
        "seconds": round(len(samples) / channels / rate, 1) if rate and channels else 0,
        "seconds_with_sound": len(loud),
        "first_sound_s": loud[0] if loud else None,
        "peak": max(map(abs, samples), default=0),
        "clipped": sum(r["clipped"] for r in rows),
    }


def main() -> int:
    ap = argparse.ArgumentParser(description=__doc__.split("\n")[0])
    ap.add_argument("wav", type=Path)
    ap.add_argument("--every", type=int, default=5, help="a row every N seconds (5), each row of its first second")
    ap.add_argument("--silences", action="store_true", help="instead, each silent span (peak < 50 over 0.1 s)")
    a = ap.parse_args()
    rate, channels, samples = read(a.wav)
    print(f"rate {rate}, channels {channels}, seconds {len(samples) / max(channels, 1) / max(rate, 1):.1f}")
    if channels != 2:
        print("only stereo files are read second by second")
        return 1
    if a.silences:
        for start, end in silences(rate, channels, samples):
            print(f"silent {start:7.1f} - {end:7.1f} s ({end - start:.1f} s)")
        return 0
    for r in seconds(rate, channels, samples, a.every):
        print(f"{r['s']:4}s  L {r['rms_l']:6}  R {r['rms_r']:6}  peak {r['peak']:6}  clipped {r['clipped']:4}  "
              f"biggest step {r['step']:6}  L/R {r['lr']:5.2f}")
    return 0


if __name__ == "__main__":
    sys.exit(main())
