"""Yaz0 and RARC: the compression and archive format of the game's .arc files, shared by the readers in this folder."""

from __future__ import annotations

import struct


def yaz0(data: bytes) -> bytes:
    """Decompress Yaz0; anything else is returned as is."""
    if data[:4] != b"Yaz0":
        return data
    size = struct.unpack(">I", data[4:8])[0]
    out = bytearray()
    i = 16
    while len(out) < size:
        code = data[i]
        i += 1
        for bit in range(8):
            if len(out) >= size:
                break
            if code & (0x80 >> bit):
                out.append(data[i])
                i += 1
                continue
            b1, b2 = data[i], data[i + 1]
            i += 2
            dist = ((b1 & 0xF) << 8 | b2) + 1
            count = b1 >> 4
            if count == 0:
                count = data[i] + 0x12
                i += 1
            else:
                count += 2
            for _ in range(count):
                out.append(out[-dist])
    return bytes(out)


def rarc_files(data: bytes):
    """Yield (name, bytes) of each file of a RARC archive."""
    data_off = struct.unpack(">I", data[0xC:0x10])[0] + 0x20
    info = 0x20
    count = struct.unpack(">I", data[info + 0x8:info + 0xC])[0]
    entries = struct.unpack(">I", data[info + 0xC:info + 0x10])[0] + 0x20
    strings = struct.unpack(">I", data[info + 0x14:info + 0x18])[0] + 0x20
    for k in range(count):
        e = entries + k * 0x14
        _, _, kind, name_off, off, size = struct.unpack(">HHHHII", data[e:e + 0x10])
        name = data[strings + name_off:data.index(b"\0", strings + name_off)].decode()
        if (kind >> 8) & 2 or name in (".", ".."):
            continue
        yield name, data[data_off + off:data_off + off + size]
