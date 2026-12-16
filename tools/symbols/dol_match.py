"""Match code and data between two DOLs built from the same SDK: functions by their bytes with the addresses
masked, data by the addresses that matched functions load.

Why: Mario Kart Wii and Super Mario Galaxy 2 link much of the same Nintendo SDK, so an SDK function has the same
instructions in both, except where it names an address (a branch target, a lis/addi pair, an r13/r2 small-data
offset). Masking those leaves a signature that finds the function in the other game, and walking two matched
functions side by side pairs each address one loads with the address the other loads at the same instruction.
"""

import bisect
import collections
import difflib
import hashlib
import struct
from pathlib import Path

D_FORM_IMMEDIATE = {
    14,
    15,
    24,
    25,
    *range(32, 56),
}  # addi addis ori oris, loads and stores


class Dol:
    """The text and data sections of a DOL, readable by guest address."""

    def __init__(self, path):
        data = Path(path).read_bytes()
        offsets = struct.unpack(">18I", data[0:0x48])
        addresses = struct.unpack(">18I", data[0x48:0x90])
        sizes = struct.unpack(">18I", data[0x90:0xD8])
        self.sections = [
            (address, data[offset : offset + size])
            for offset, address, size in zip(offsets, addresses, sizes, strict=True)
            if size
        ]
        # The start addresses of the text sections (the header's first 7 entries; empty ones are left out above).
        self.text = {address for address, size in zip(addresses[:7], sizes[:7], strict=True) if size}

    def read(self, address, size):
        for start, blob in self.sections:
            if start <= address and address + size <= start + len(blob):
                return blob[address - start : address - start + size]
        return None

    def words(self, address, size):
        blob = self.read(address, size)
        return None if blob is None else struct.unpack(f">{size // 4}I", blob)


def address_operands(words):
    """Per instruction, the absolute address it forms, if any: (index, kind) -> needs sda bases, see absolute()."""
    hi = {}
    for index, word in enumerate(words):
        opcode = word >> 26
        rd, ra = (word >> 21) & 31, (word >> 16) & 31
        imm = word & 0xFFFF
        simm = imm - 0x10000 if imm & 0x8000 else imm
        if opcode == 15 and ra == 0:  # lis rD, imm
            hi[rd] = imm << 16
            yield index, None
            continue
        if opcode in D_FORM_IMMEDIATE and opcode != 15:
            if ra in (2, 13):
                yield index, ("sda", ra, simm)
            elif ra in hi:
                base = hi[ra]
                value = (base | imm) if opcode == 24 else (base + simm) & 0xFFFFFFFF
                yield index, ("abs", value)
                if opcode in (14, 24) and rd != ra:
                    hi.pop(rd, None)
                continue
        if opcode in D_FORM_IMMEDIATE or opcode == 31:
            hi.pop(rd, None)


def mask(words):
    """The words with every address bit cleared: branch targets, lis/addi pairs and small-data offsets."""
    masked = list(words)
    for index, word in enumerate(words):
        if word >> 26 == 18:  # b, bl
            masked[index] = word & 0xFC000003
    for index, _operand in address_operands(words):
        masked[index] &= 0xFFFF0000
    return masked


def signature(words):
    return hashlib.blake2b(
        struct.pack(f">{len(words)}I", *mask(words)), digest_size=16
    ).digest()


def branch_targets(address, words):
    """(index, target) of every b/bl with a relative target."""
    for index, word in enumerate(words):
        if word >> 26 == 18 and not word & 2:
            offset = word & 0x03FFFFFC
            if offset & 0x02000000:
                offset -= 0x04000000
            yield index, (address + index * 4 + offset) & 0xFFFFFFFF


def is_placeholder(name):
    return name.startswith(("fn_", "func_", "lbl_", "sym_", "zz_"))


def names_compatible(src, dst):
    """Whether dst can be the same function as src: unnamed on either side, or one name inside the other."""
    if is_placeholder(src) or is_placeholder(dst):
        return True
    a, b = src.lower().replace("_", ""), dst.lower().replace("_", "")
    return a in b or b in a


class Matcher:
    """Function and data correspondences from a DOL and function list on each side.

    functions: {address: (name, size)} with size > 0.
    """

    def __init__(
        self, src_dol, src_functions, src_sda, dst_dol, dst_functions, dst_sda
    ):
        self.src, self.dst = Dol(src_dol), Dol(dst_dol)
        self.src_functions, self.dst_functions = src_functions, dst_functions
        self.src_sda, self.dst_sda = src_sda, dst_sda
        self.functions = {}  # src function -> (dst function, method)
        self.votes = collections.defaultdict(
            collections.Counter
        )  # src address -> dst addresses
        self.absent = (
            set()
        )  # src functions whose gap between matched neighbours is empty in dst
        self._match_functions()
        self._anchors = sorted(self.functions.items())
        self._anchor_starts = [a for a, _ in self._anchors]
        self._dst_starts = sorted(self.dst_functions)
        self._collect_votes()

    def _words(self, side, address, size):
        dol = self.src if side == "src" else self.dst
        return dol.words(address, size) if size and size % 4 == 0 else None

    def _match_functions(self):
        dst_by_signature = collections.defaultdict(list)
        dst_by_name = collections.defaultdict(list)
        for address, (name, size) in self.dst_functions.items():
            words = self._words("dst", address, size)
            if words:
                dst_by_signature[(size, signature(words))].append(address)
            dst_by_name[name].append(address)
        for address, (name, size) in self.src_functions.items():
            words = self._words("src", address, size)
            if not words:
                continue
            key = (size, signature(words))
            placeholder = is_placeholder(name)
            named = [] if placeholder else dst_by_name.get(name, [])
            same_bytes = dst_by_signature.get(key, [])
            if len(named) == 1:
                self.functions[address] = (
                    named[0],
                    "name+bytes" if named[0] in same_bytes else "name",
                )
            elif len(same_bytes) == 1 and size >= 16:
                # Small functions repeat across an SDK (getters, empty debug prints): two real names that differ
                # are two functions, however alike their bytes.
                dst_name = self.dst_functions[same_bytes[0]][0]
                if placeholder or is_placeholder(dst_name) or dst_name == name:
                    self.functions[address] = (same_bytes[0], "bytes")

    def match_by_neighbours(self, address, threshold=0.6, max_gap=64):
        """Link order is kept per library: a src function between two matched ones can only be in the same gap of
        dst. An empty gap means dst does not link it; otherwise the most similar candidate (masked words) wins.
        Records the result in functions or absent; returns nothing."""
        if (
            address in self.functions
            or address in self.absent
            or address not in self.src_functions
        ):
            return
        size = self.src_functions[address][1]
        bounds = self._gap(address)
        if bounds is None:
            return
        low, high = bounds
        dst_starts = self._dst_starts
        gap = dst_starts[
            bisect.bisect_right(dst_starts, low) : bisect.bisect_left(dst_starts, high)
        ]
        # A candidate Garigari already names is another function, unless one name contains the other (the decomps
        # spell some differently: OS_Alarm_InsertAlarm and InsertAlarm).
        src_name = self.src_functions[address][0]
        gap = [candidate for candidate in gap if names_compatible(src_name, self.dst_functions[candidate][0])]
        if not gap:
            self.absent.add(address)
            return
        src_words = self._words("src", address, size)
        if not src_words or len(gap) > max_gap:
            return
        best, best_ratio = None, 0.0
        for candidate in gap:
            dst_words = self._words("dst", candidate, self.dst_functions[candidate][1])
            if not dst_words:
                continue
            ratio = difflib.SequenceMatcher(
                None, mask(src_words), mask(dst_words), autojunk=False
            ).ratio()
            if ratio > best_ratio:
                best, best_ratio = candidate, ratio
        if best is not None and best_ratio >= threshold:
            self.functions[address] = (best, f"neighbours({best_ratio:.2f})")

    def _gap(self, address, reach=4, slack=0x400):
        """(dst low, dst high) between the nearest matched neighbours of a src address that agree with each other:
        dst in the same order and a dst span no larger than the src span plus slack (libraries are linked in a
        different order in each game, so only neighbours inside the same library bound a gap)."""
        index = bisect.bisect_left(self._anchor_starts, address)
        for distance in range(reach * 2):
            for before in range(min(distance, reach) + 1):
                after = distance - before
                if (
                    after > reach
                    or index - 1 - before < 0
                    or index + after >= len(self._anchors)
                ):
                    continue
                src_low, (dst_low, _) = self._anchors[index - 1 - before]
                src_high, (dst_high, _) = self._anchors[index + after]
                if 0 < dst_high - dst_low <= (src_high - src_low) + slack:
                    return dst_low, dst_high
        return None

    def _absolute(self, operand, sda):
        if operand is None:
            return None
        if operand[0] == "abs":
            return operand[1]
        _, register, simm = operand
        return (sda[register] + simm) & 0xFFFFFFFF

    def _collect_votes(self):
        for src_address, (dst_address, _) in self.functions.items():
            src_words = self._words(
                "src", src_address, self.src_functions[src_address][1]
            )
            dst_words = self._words(
                "dst", dst_address, self.dst_functions[dst_address][1]
            )
            if not src_words or not dst_words:
                continue
            aligned = self._align(src_words, dst_words)
            dst_operands = dict(address_operands(dst_words))
            for index, operand in address_operands(src_words):
                a = self._absolute(operand, self.src_sda)
                b = self._absolute(
                    dst_operands.get(aligned.get(index, -1)), self.dst_sda
                )
                if a is not None and b is not None:
                    self.votes[a][b] += 1
            dst_targets = dict(branch_targets(dst_address, dst_words))
            for index, target in branch_targets(src_address, src_words):
                if aligned.get(index, -1) in dst_targets:
                    self.votes[target][dst_targets[aligned[index]]] += 1

    @staticmethod
    def _align(src_words, dst_words):
        """src instruction index -> dst index, over the runs that are equal once addresses are masked (the same
        function from two SDK versions differs by a few inserted or removed instructions)."""
        src_masked, dst_masked = mask(src_words), mask(dst_words)
        if src_masked == dst_masked:
            return {index: index for index in range(len(src_words))}
        matcher = difflib.SequenceMatcher(None, src_masked, dst_masked, autojunk=False)
        aligned = {}
        for block in matcher.get_matching_blocks():
            if block.size >= 2:
                aligned.update({block.a + k: block.b + k for k in range(block.size)})
        return aligned

    def resolve(self, address, objects):
        """dst address for a src address: matched function (or an offset inside one), a direct vote, or an offset
        inside a src object whose start has a vote. objects: [(start, size)] of src data symbols, sorted."""
        if address in self.functions:
            return self.functions[address][0], self.functions[address][1]
        self.match_by_neighbours(address)
        if address in self.functions:
            return self.functions[address][0], self.functions[address][1]
        if address in self.absent:
            return None, "absent"
        for start, (_name, size) in self._containing(self.src_functions, address):
            if start in self.functions:
                dst_start = self.functions[start][0]
                src_words = self._words("src", start, size)
                dst_words = self._words("dst", dst_start, self.dst_functions[dst_start][1])
                index = self._align(src_words, dst_words).get((address - start) // 4) if src_words and dst_words else None
                if index is None or (address - start) % 4:
                    return None, "none"
                return dst_start + index * 4, "inside-function"
        if address in self.votes:
            best, count = self.votes[address].most_common(1)[0]
            return best, f"loaded({count})"
        for start, size in objects:
            if start < address < start + size and start in self.votes:
                best, count = self.votes[start].most_common(1)[0]
                return best + (address - start), f"inside-object({count})"
        return self._interpolate(address)

    def _interpolate(self, address, reach=0x20):
        """Variables of one translation unit keep their order and spacing: when the nearest loaded addresses on
        both sides (within reach) moved by the same delta, this one moved by it too."""
        voted = sorted(a for a in self.votes if abs(a - address) <= reach)
        below = [a for a in voted if a < address]
        above = [a for a in voted if a > address]
        if not below or not above:
            return None, "none"
        deltas = {self.votes[a].most_common(1)[0][0] - a for a in (below[-1], above[0])}
        if len(deltas) != 1:
            return None, "none"
        return address + deltas.pop(), "interpolated"

    @staticmethod
    def _containing(functions, address):
        for start, (name, size) in functions.items():
            if start <= address < start + size:
                yield start, (name, size)
