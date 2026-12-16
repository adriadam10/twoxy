"""Dolphin's version of TWOXY_STAGE: a game patch that makes a new file enter a stage instead of the prologue.

Why: a reference of a galaxy in Dolphin (dolphin_ref.sh) would otherwise need the prologue and Starship Mario walked
through blindly with the pipe's buttons; this reaches it with the prologue's own route (a new file 1).

How: GameSequenceFunction::requestChangeStageAfterFileSelect (0x804D62C0), on a file whose opening is not done,
calls requestChangeStage("PeachCastleGalaxy", 1, -1, 0) and setOpening. The patch rewrites that branch to do what
runtime/src/game/stage_jump.cpp does for Galaxy:N: PlayResultInStageHolder::reset, fn_804D8460(name, N, -1, null)
and GameSequenceInGame::setInStage(name). The branch has 7 words; the rest goes in the stars == 0 branch, which a new
file never reaches. The stage name is one already in the DOL (every galaxy's is), so nothing is written to free
memory.

Usage: python3 tools/imagen/dolphin_stage.py IslandFleetGalaxy:1 > build/dolphin/user/GameSettings/SB4E01.ini
  (dolphin_ref.sh does it with DOLPHIN_STAGE=Galaxy:N.) Reads the DOL from game/sys/main.dol.
"""

import argparse
import struct
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]

NEW_FILE = 0x804D63C0  # the new-file branch: 7 words, then the epilogue at 0x804D63DC
SPARE = 0x804D6318  # the stars == 0 branch: 8 words, unused by a new file
EPILOGUE = 0x804D63DC
GET_IN_GAME = 0x804D59E0  # GameSequenceFunction::getGameSequenceInGame
GET_IN_STAGE_HOLDER = 0x804B3F90  # GameSequenceInGame::getPlayResultInStageHolder
RESET_IN_STAGE = 0x804C8D70  # PlayResultInStageHolder::reset
CHANGE_NO_SELECT = 0x804D8460  # requestChangeStage, no star select
SET_IN_STAGE = 0x804B3F00  # GameSequenceInGame::setInStage


def addi(d: int, a: int, imm: int) -> int:
    return 14 << 26 | d << 21 | a << 16 | imm & 0xFFFF


def addis(d: int, a: int, imm: int) -> int:
    return 15 << 26 | d << 21 | a << 16 | imm & 0xFFFF


def mr(a: int, s: int) -> int:
    return 31 << 26 | s << 21 | a << 16 | s << 11 | 444 << 1


def branch(pc: int, target: int, link: bool) -> int:
    return 18 << 26 | (target - pc) & 0x3FFFFFC | int(link)


def string_address(dol: bytes, name: str) -> int:
    """Address of a NUL-terminated `name` in the DOL's sections (the first one preceded by a NUL)."""
    offsets = struct.unpack(">18I", dol[0:72])
    addresses = struct.unpack(">18I", dol[72:144])
    sizes = struct.unpack(">18I", dol[144:216])
    needle = b"\0" + name.encode() + b"\0"
    at = dol.find(needle)
    while at >= 0:
        for offset, address, size in zip(offsets, addresses, sizes):
            if offset <= at + 1 < offset + size:
                return address + at + 1 - offset
        at = dol.find(needle, at + 1)
    sys.exit(f"{name} is not in the DOL: not a stage name (StageData/ of the disc)")


def words(name_at: int, scenario: int) -> list[tuple[int, int]]:
    hi = (name_at + 0x8000) >> 16
    lo = name_at - (hi << 16)
    first = [
        addis(31, 0, hi),
        addi(31, 31, lo),  # r31 = name (saved by the prologue)
        branch(NEW_FILE + 8, GET_IN_GAME, True),
        branch(NEW_FILE + 12, GET_IN_STAGE_HOLDER, True),
        branch(NEW_FILE + 16, RESET_IN_STAGE, True),
        mr(3, 31),
        branch(NEW_FILE + 24, SPARE, False),
    ]
    second = [
        addi(4, 0, scenario),
        addi(5, 0, -1),
        addi(6, 0, 0),
        branch(SPARE + 12, CHANGE_NO_SELECT, True),
        branch(SPARE + 16, GET_IN_GAME, True),
        mr(4, 31),
        branch(SPARE + 24, SET_IN_STAGE, True),
        branch(SPARE + 28, EPILOGUE, False),
    ]
    return [(NEW_FILE + 4 * i, w) for i, w in enumerate(first)] + [
        (SPARE + 4 * i, w) for i, w in enumerate(second)
    ]


def main() -> None:
    parser = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    parser.add_argument("stage", help="Galaxy:N, e.g. IslandFleetGalaxy:1")
    parser.add_argument("--dol", type=Path, default=ROOT / "game/sys/main.dol")
    args = parser.parse_args()
    name, _, scenario = args.stage.partition(":")
    if not scenario.isdigit():
        sys.exit(
            "give the scenario too (Galaxy:N): the star select screen would need the pointer"
        )
    name_at = string_address(args.dol.read_bytes(), name)
    print("[OnFrame]")
    print(f"$twoxy stage {args.stage}")
    for address, word in words(name_at, int(scenario)):
        print(f"0x{address:08X}:dword:0x{word:08X}")
    print("[OnFrame_Enabled]")
    print(f"$twoxy stage {args.stage}")


if __name__ == "__main__":
    main()
