#!/usr/bin/env python3
"""PPM (P6) -> PNG, standard library only."""
import os
import struct
import sys
import zlib

def chunk(kind, data):
    return struct.pack(">I", len(data)) + kind + data + struct.pack(">I", zlib.crc32(kind + data))

for path in sys.argv[1:]:
    magic, size, _, pixels = open(path, "rb").read().split(b"\n", 3)
    assert magic == b"P6"
    w, h = map(int, size.split())
    raw = b"".join(b"\x00" + pixels[y * w * 3:(y + 1) * w * 3] for y in range(h))
    open(path[:-4] + ".png", "wb").write(
        b"\x89PNG\r\n\x1a\n" + chunk(b"IHDR", struct.pack(">IIBBBBB", w, h, 8, 2, 0, 0, 0))
        + chunk(b"IDAT", zlib.compress(raw, 9)) + chunk(b"IEND", b""))
    os.remove(path)
