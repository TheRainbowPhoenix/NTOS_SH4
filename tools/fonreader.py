#!/usr/bin/env python3
"""fonreader.py: read the raster fonts (FNT resources) out of a Windows 3.x/NT .FON (NE executable).
Used by mkwinfon.py.  `fonreader.py file.fon` lists the faces."""
import struct, sys

def faces(path):
    d = open(path, "rb").read()
    ne = struct.unpack_from("<I", d, 0x3C)[0]
    assert d[ne:ne + 2] == b"NE", "not an NE file"
    rt = ne + struct.unpack_from("<H", d, ne + 0x24)[0]
    shift = struct.unpack_from("<H", d, rt)[0]
    p = rt + 2
    out = []
    while True:
        t = struct.unpack_from("<H", d, p)[0]
        if t == 0:
            break
        n = struct.unpack_from("<H", d, p + 2)[0]
        p += 8
        for _ in range(n):
            off, ln = struct.unpack_from("<HH", d, p)
            p += 12
            if t == 0x8008:
                out.append(parse_fnt(d[off << shift:(off << shift) + (ln << shift)]))
    return out

def parse_fnt(b):
    u16 = lambda o: struct.unpack_from("<H", b, o)[0]
    u32 = lambda o: struct.unpack_from("<I", b, o)[0]
    ver = u16(0)
    f = dict(version=ver, points=u16(68), vres=u16(70), hres=u16(72), ascent=u16(74), intlead=u16(76),
             italic=b[80], weight=u16(83), charset=b[85], pixwidth=u16(86), height=u16(88), pitch=b[90],
             avgwidth=u16(91), maxwidth=u16(93), first=b[95], last=b[96], default=b[97], brk=b[98])
    faceoff = u32(105)
    name = b[faceoff:b.index(0, faceoff)].decode("latin-1") if faceoff else "?"
    f["face"] = name
    bitsoff = u32(113)
    n = f["last"] - f["first"] + 2          # one extra entry for the default/blank glyph
    pos = 118 if ver < 0x300 else 148
    glyphs = []
    for i in range(n):
        if ver < 0x300:
            w, o = struct.unpack_from("<HH", b, pos + 4 * i)
        else:
            w, o = struct.unpack_from("<HI", b, pos + 6 * i)
        strips = (w + 7) // 8
        rows = []
        for y in range(f["height"]):
            row = bytearray()
            for s in range(strips):
                row.append(b[o + s * f["height"] + y])
            rows.append(bytes(row))
        glyphs.append((w, rows))
    f["glyphs"] = glyphs
    return f

if __name__ == "__main__":
    for path in sys.argv[1:]:
        for f in faces(path):
            print(path.split("/")[-1], f["face"], "pt", f["points"], "h", f["height"], "asc", f["ascent"], "w", f["weight"],
                  "avg", f["avgwidth"], "max", f["maxwidth"], "chars", f["first"], f["last"], "ver", hex(f["version"]))
