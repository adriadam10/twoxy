#!/usr/bin/env python3
"""Census of the SDK structure offsets that changed between Mario Kart Wii and SB4E01 under the runtime's natives.

Why: the natives inherited from Wiicompiled were written against Mario Kart Wii's SDK and moved to SB4E01 addresses
by symbol, but the offsets they read inside SDK objects (`Memory::Read32(base + 0x1B34)`) were not checked: SMG2's
RFL keeps its working flag at +0x1B20, not +0x1B34, and the game stayed on "Initializing Mii". For every registered
native this pairs the SB4E01 function with its Mario Kart Wii one (`dol_match.Matcher`), aligns the two instruction
streams with the load/store offsets masked, and lists each aligned load or store whose offset differs. The functions
it calls (`bl` and tail `b`, to --depth levels) are compared too, since the native replaces them as well:
RFLiIsWorking is one tail call to RFLiGetWorking, which reads the flag. An offset that differs and that the native's
source file spells (the Mario Kart Wii value) is the likely bug.

Usage: tools/symbols/struct_offsets.py --mkw MKW_SYMBOLS --mkw-dol MKW_DOL --smg2 SMG2_SYMBOLS --smg2-dol SMG2_DOL
  [--runtime DIR] [--depth N]
Output (TSV): smg2 address, native's function, function compared (itself or a callee), native source, mkw offset,
  smg2 offset, spelled in source (yes/no), instruction similarity of the two functions. Functions whose code is the
  same with addresses masked are not listed.
"""

import argparse
import difflib
import re
import sys
from pathlib import Path

from check_natives import REGISTRATION
from dol_match import Matcher, address_operands, branch_targets, mask
from runtime_addresses import MKW_SDA, SMG2_SDA, load_symbols

MEMORY_OPS = range(32, 56)  # lwz ... stfdu: D-form loads and stores
STACK = 1


def functions(symbols_path: Path) -> dict[int, tuple[str, int]]:
    _by_name, by_address = load_symbols(symbols_path)
    return {
        a: (n, s) for a, (n, kind, s) in by_address.items() if kind == "function" and s
    }


def field_accesses(words: tuple[int, ...]) -> set[int]:
    """Indexes of the loads and stores whose displacement is a structure offset: not stack, small data or lis-based."""
    addressed = {index for index, _ in address_operands(words)}
    return {
        index
        for index, word in enumerate(words)
        if word >> 26 in MEMORY_OPS
        and (word >> 16) & 31 not in (STACK, 2, 13)
        and index not in addressed
    }


def offset_mask(words: tuple[int, ...]) -> list[int]:
    """mask() plus the displacement of every structure field access."""
    masked = mask(words)
    for index in field_accesses(words):
        masked[index] &= 0xFFFF0000
    return masked


def displacement(word: int) -> int:
    value = word & 0xFFFF
    return value - 0x10000 if value & 0x8000 else value


def changed_offsets(mkw_words, smg2_words) -> tuple[list[tuple[int, int]], float]:
    """[(mkw offset, smg2 offset)] of aligned loads/stores whose offset differs, and the similarity ratio."""
    a, b = offset_mask(mkw_words), offset_mask(smg2_words)
    matcher = difflib.SequenceMatcher(None, a, b, autojunk=False)
    fields = field_accesses(mkw_words)
    pairs = set()
    for tag, i1, i2, j1, _j2 in matcher.get_opcodes():
        if tag != "equal":
            continue
        for k in range(i2 - i1):
            x, y = mkw_words[i1 + k], smg2_words[j1 + k]
            if i1 + k in fields and x != y and (x ^ y) & 0xFFFF0000 == 0:
                pairs.add((displacement(x), displacement(y)))
    return sorted(pairs), matcher.ratio()


def registrations(runtime: Path) -> dict[int, tuple[str, Path]]:
    """{smg2 address: (native, source file)}."""
    found = {}
    for path in sorted(runtime.rglob("*.cpp")):
        for address, native in REGISTRATION.findall(path.read_text(errors="replace")):
            found.setdefault(int(address, 16), (native, path))
    return found


def spelled(source_text: str, offset: int) -> bool:
    """Whether the source spells the offset in hex; single digits match everything, so they never count."""
    return (
        offset > 9
        and re.search(rf"0x0*{offset:X}\b", source_text, re.IGNORECASE) is not None
    )


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    parser.add_argument("--mkw", type=Path, required=True)
    parser.add_argument("--mkw-dol", type=Path, required=True)
    parser.add_argument("--smg2", type=Path, required=True)
    parser.add_argument("--smg2-dol", type=Path, required=True)
    parser.add_argument(
        "--runtime", type=Path, default=Path(__file__).resolve().parents[2] / "runtime"
    )
    parser.add_argument(
        "--depth", type=int, default=2, help="levels of callees compared (default 2)"
    )
    args = parser.parse_args()

    mkw_functions, smg2_functions = functions(args.mkw), functions(args.smg2)
    matcher = Matcher(
        args.mkw_dol, mkw_functions, MKW_SDA, args.smg2_dol, smg2_functions, SMG2_SDA
    )
    smg2_to_mkw = {dst: src for src, (dst, _method) in matcher.functions.items()}

    def callees(address: int) -> set[int]:
        words = matcher.dst.words(address, smg2_functions[address][1])
        return {
            target
            for _index, target in branch_targets(address, words)
            if target in smg2_functions
        }

    def compare(native: int, function: int, text: str, source: str) -> list[str]:
        mkw_address = smg2_to_mkw.get(function)
        if mkw_address is None:
            return []
        mkw_words = matcher.src.words(mkw_address, mkw_functions[mkw_address][1])
        smg2_words = matcher.dst.words(function, smg2_functions[function][1])
        if mask(mkw_words) == mask(smg2_words):
            return []
        pairs, ratio = changed_offsets(mkw_words, smg2_words)
        prefix = f"0x{native:08X}\t{smg2_functions[native][0]}\t{smg2_functions[function][0]}\t{source}"
        if not pairs:
            return [f"{prefix}\t-\t-\t-\t{ratio:.2f}"]
        return [
            f"{prefix}\t0x{m & 0xFFFF:X}\t0x{s & 0xFFFF:X}\t{'yes' if spelled(text, m) else 'no'}\t{ratio:.2f}"
            for m, s in pairs
        ]

    rows, unpaired, same = [], [], 0
    for address, (_native, path) in sorted(registrations(args.runtime).items()):
        if address not in smg2_functions:
            continue
        if address not in smg2_to_mkw:
            unpaired.append(f"0x{address:08X} {smg2_functions[address][0]}")
            continue
        text, source = (
            path.read_text(errors="replace"),
            str(path.relative_to(args.runtime)),
        )
        seen, level, found = {address}, [address], []
        for _ in range(args.depth + 1):
            following = set()
            for function in level:
                following |= callees(function) - seen
                found += compare(address, function, text, source)
            seen |= following
            level = sorted(following)
        rows += found
        same += not found

    print(
        "smg2\tnative\tcompared\tsource\tmkw_offset\tsmg2_offset\tin_source\tsimilarity"
    )
    print("\n".join(rows))
    differ = len({row.split("\t")[0] for row in rows})
    print(
        f"{same} natives on identical code (with their callees), {differ} differ, "
        f"{len(unpaired)} without a Mario Kart Wii counterpart",
        file=sys.stderr,
    )
    for line in unpaired:
        print(f"  unpaired: {line}", file=sys.stderr)
    return 0


if __name__ == "__main__":
    sys.exit(main())
