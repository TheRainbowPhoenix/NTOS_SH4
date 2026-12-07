#!/usr/bin/env python3
"""mkico.py SRC.ico|png DST.ico [SIZE]  -- re-encode an icon as one SIZE x SIZE (default 32) 8-bit .ico with an AND mask,
the form RC accepts.  Picks the largest image <= SIZE in the source (or scales down), keeps alpha as transparency."""
import sys, struct
from PIL import Image

def convert(src, dst, size=32):
    ic = Image.open(src)
    avail = sorted(ic.info.get('sizes', [ic.size]))
    pick = [s for s in avail if s[0] <= size]
    if pick and getattr(ic, 'format', '') == 'ICO':
        ic.size = pick[-1]
    im = ic.convert('RGBA')
    if im.size != (size, size):
        im = im.resize((size, size), Image.NEAREST if im.size[0] * 2 == size else Image.LANCZOS)
    alpha = im.getchannel('A').point(lambda a: 255 if a >= 128 else 0)
    rgb = Image.new('RGB', im.size, (0, 0, 0)); rgb.paste(im.convert('RGB'), mask=alpha)
    p = rgb.quantize(colors=255, method=Image.MEDIANCUT, dither=Image.NONE)
    pal = p.getpalette()[:255 * 3]
    # index 255 is unused; transparent pixels use index 0 (black) with the AND mask set
    w = h = size
    px = p.load(); al = alpha.load()
    xor = bytearray(); andm = bytearray()
    for y in range(h - 1, -1, -1):
        xor += bytes(px[x, y] for x in range(w))
        row = 0
        bits = bytearray((w + 31) // 32 * 4)
        for x in range(w):
            if al[x, y] == 0: bits[x // 8] |= 0x80 >> (x & 7)
        andm += bits
    hdr = struct.pack('<IiiHHIIiiII', 40, w, h * 2, 1, 8, 0, len(xor) + len(andm), 0, 0, 256, 0)
    palb = b''.join(bytes((pal[i * 3 + 2], pal[i * 3 + 1], pal[i * 3], 0)) if i * 3 < len(pal) else b'\0\0\0\0' for i in range(256))
    img = hdr + palb + bytes(xor) + bytes(andm)
    out = struct.pack('<HHH', 0, 1, 1) + struct.pack('<BBBBHHII', w, h, 0, 0, 1, 8, len(img), 22) + img
    open(dst, 'wb').write(out)

if __name__ == '__main__':
    convert(sys.argv[1], sys.argv[2], int(sys.argv[3]) if len(sys.argv) > 3 else 32)
