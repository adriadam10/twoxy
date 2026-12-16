"""Where a boot run's files live: build/run/NAME.{log,ctl,json,stopped} and its shots in build/run/NAME/.

The root is the repo's unless TWOXY_RUN_DIR moves build/run (the tests' temporary folders). From mkw-recomp's
tools/runner/paths.py (MIT, same author).
"""

from __future__ import annotations

import os
from dataclasses import dataclass, field
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
NATIVE = ROOT / "build/smg2/native"   # the runtime's folder: portable.txt and UserData/Config.toml


def run_dir() -> Path:
    return Path(os.environ.get("TWOXY_RUN_DIR") or ROOT / "build/run")


@dataclass(frozen=True)
class Run:
    name: str
    dir: Path = field(default_factory=run_dir, compare=False)

    @property
    def log(self) -> Path:
        return self.dir / f"{self.name}.log"

    @property
    def fifo(self) -> Path:
        return self.dir / f"{self.name}.ctl"

    @property
    def json(self) -> Path:
        return self.dir / f"{self.name}.json"

    @property
    def shots(self) -> Path:
        return self.dir / self.name

    @property
    def wav(self) -> Path:
        """What the game played, when launched with --wav (TWOXY_AUDIO_WAV)."""
        return self.dir / f"{self.name}.wav"

    @property
    def stopped(self) -> Path:
        """Left by `ctl.py NAME stop`: the end was asked for, not a crash or the OOM killer."""
        return self.dir / f"{self.name}.stopped"
