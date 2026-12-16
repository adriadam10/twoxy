"""GX texture formats to RGBA images, shared by the readers in this folder (I4, I8, IA4, IA8, RGB565, RGB5A3)."""

from __future__ import annotations

import struct

from PIL import Image

# format: (block width, block height, bits per pixel)
BLOCKS = {
    0: (8, 8, 4),
    1: (8, 4, 8),
    2: (8, 4, 8),
    3: (4, 4, 16),
    4: (4, 4, 16),
    5: (4, 4, 16),
}
NAMES = {
    0: "I4",
    1: "I8",
    2: "IA4",
    3: "IA8",
    4: "RGB565",
    5: "RGB5A3",
    6: "RGBA8",
    14: "CMPR",
}


def _texel(fmt: int, v: int) -> tuple[int, int, int, int]:
    if fmt == 0:
        i = v * 17
        return i, i, i, i
    if fmt == 1:
        return v, v, v, v
    if fmt == 2:
        a, i = (v >> 4) * 17, (v & 15) * 17
        return i, i, i, a
    if fmt == 3:
        a, i = v >> 8, v & 0xFF
        return i, i, i, a
    if fmt == 4:
        r, g, b = (v >> 11) & 31, (v >> 5) & 63, v & 31
        return r * 255 // 31, g * 255 // 63, b * 255 // 31, 255
    if v & 0x8000:
        r, g, b = (v >> 10) & 31, (v >> 5) & 31, v & 31
        return r * 255 // 31, g * 255 // 31, b * 255 // 31, 255
    a = ((v >> 12) & 7) * 255 // 7
    return ((v >> 8) & 15) * 17, ((v >> 4) & 15) * 17, (v & 15) * 17, a


def decode(fmt: int, data: bytes, width: int, height: int) -> Image.Image:
    """Decode a GX texture (tiled, big-endian) into an RGBA image."""
    if fmt not in BLOCKS:
        raise ValueError(f"GX format {NAMES.get(fmt, fmt)} not decoded")
    bw, bh, bpp = BLOCKS[fmt]
    px = bytearray(width * height * 4)
    bit = 0
    for ty in range(0, height, bh):
        for tx in range(0, width, bw):
            for y in range(bh):
                for x in range(bw):
                    if bpp == 4:
                        v = (data[bit >> 3] >> (4 - (bit & 4))) & 15
                    elif bpp == 8:
                        v = data[bit >> 3]
                    else:
                        v = struct.unpack(">H", data[bit >> 3 : (bit >> 3) + 2])[0]
                    bit += bpp
                    if tx + x < width and ty + y < height:
                        o = ((ty + y) * width + tx + x) * 4
                        px[o : o + 4] = bytes(_texel(fmt, v))
    return Image.frombytes("RGBA", (width, height), bytes(px))


def tpl_images(data: bytes):
    """Yield (width, height, format, image) of each image of a TPL file."""
    count, table = struct.unpack(">II", data[4:12])
    for n in range(count):
        header = struct.unpack(">I", data[table + 8 * n : table + 8 * n + 4])[0]
        height, width, fmt, off = struct.unpack(">HHII", data[header : header + 12])
        img = decode(fmt, data[off:], width, height) if fmt in BLOCKS else None
        yield width, height, fmt, img
