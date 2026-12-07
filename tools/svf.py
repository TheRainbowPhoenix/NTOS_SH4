#!/usr/bin/env python3
"""svf.py -- build and preview the user's SVF (VEC1/VEC2) vector icons.  Coordinates BE int16, colours RGB555.
Ops: 01 fill,stroke | 60 viewbox w,h | 10 rect | 11 rect+border | 20 circle | 21 ellipse(bbox) | 22 arc | 30 line |
31 thick line | 40 polygon | 50 text | 00 end.  Preview mirrors lib/w32/svf.c (integer, no anti-aliasing)."""
import struct, math
from PIL import Image, ImageDraw

def c555(rgb):
    r, g, b = [(v * 31 + 127) // 255 for v in rgb]
    return (r << 10) | (g << 5) | b
def hexc(s):
    s = s.lstrip('#'); return tuple(int(s[i:i + 2], 16) for i in (0, 2, 4))
NONE = 0xFFFF

class Svf:
    def __init__(self, vw=32, vh=32):
        self.b = bytearray(b'VEC2'); self.b += bytes([0x60]) + struct.pack('>HH', vw, vh)
    def _w(self, *v): self.b += struct.pack('>' + 'h' * len(v), *v)
    def colors(self, fill=None, stroke=None):
        f = NONE if fill is None else c555(hexc(fill)); s = NONE if stroke is None else c555(hexc(stroke))
        self.b += bytes([1]) + struct.pack('>HH', f, s)
    def rect(self, l, t, r, b): self.b += bytes([0x10]); self._w(l, t, r, b)
    def circle(self, cx, cy, r): self.b += bytes([0x20]); self._w(cx, cy, r)
    def ellipse(self, l, t, r, b): self.b += bytes([0x21]); self._w(l, t, r, b)
    def line(self, x0, y0, x1, y1, w=1):
        if w == 1: self.b += bytes([0x30]); self._w(x0, y0, x1, y1)
        else: self.b += bytes([0x31]); self._w(x0, y0, x1, y1); self.b += bytes([w])
    def poly(self, pts):
        assert 3 <= len(pts) <= 255
        self.b += bytes([0x40, len(pts)])
        for x, y in pts: self._w(x, y)
    def end(self): self.b += b'\0'; return bytes(self.b)

def render(data, w, h, bg=None):
    """Software preview with the same rules as the C renderer."""
    S = 1
    im = Image.new('RGBA', (w, h), bg or (0, 0, 0, 0)); d = ImageDraw.Draw(im)
    def col(c):
        return ((((c >> 10) & 31) * 255 // 31), (((c >> 5) & 31) * 255 // 31), ((c & 31) * 255 // 31), 255)
    p = 4; fill = stroke = NONE; vw = vh = 32
    sw = lambda v: int(v * w / vw)
    def CX(v): return sw(v)
    def CY(v): return int(v * h / vh)
    rd = lambda o: struct.unpack('>h', data[o:o + 2])[0]
    while p < len(data):
        op = data[p]; p += 1
        if op == 0: break
        if op == 1:
            fill, stroke = struct.unpack('>HH', data[p:p + 4]); p += 4
        elif op == 0x60:
            vw, vh = struct.unpack('>HH', data[p:p + 4]); p += 4
        elif op == 0x40:
            n = data[p]; p += 1; pts = []
            for i in range(n):
                pts.append((CX(rd(p)), CY(rd(p + 2)))); p += 4
            if fill != NONE: d.polygon(pts, fill=col(fill))
            if stroke != NONE: d.line(pts + [pts[0]], fill=col(stroke), width=1)
        elif op in (0x10, 0x11, 0x21, 0x30, 0x31):
            a, b_, c, e = rd(p), rd(p + 2), rd(p + 4), rd(p + 6)
            ex = data[p + 8] if op in (0x11, 0x31) else 1
            p += 9 if op in (0x11, 0x31) else 8
            X0, Y0, X1, Y1 = CX(a), CY(b_), CX(c), CY(e)
            if op in (0x10, 0x11):
                if fill != NONE: d.rectangle([X0, Y0, X1 - 1, Y1 - 1], fill=col(fill))
                if stroke != NONE:
                    bw = max(1, min(16, ex * w // vw))
                    d.rectangle([X0, Y0, X1 - 1, Y1 - 1], outline=col(stroke), width=bw)
            elif op == 0x21:
                if fill != NONE: d.ellipse([X0, Y0, X1 - 1, Y1 - 1], fill=col(fill))
                if stroke != NONE: d.ellipse([X0, Y0, X1 - 1, Y1 - 1], outline=col(stroke))
            else:
                if stroke != NONE: d.line([X0, Y0, X1, Y1], fill=col(stroke), width=max(1, min(8, ex * w // vw)) if op == 0x31 else 1)
        elif op == 0x20:
            a, b_, r = rd(p), rd(p + 2), rd(p + 4); p += 6
            cx, cy, rx, ry = CX(a), CY(b_), sw(r), int(r * h / vh)
            if fill != NONE: d.ellipse([cx - rx, cy - ry, cx + rx, cy + ry], fill=col(fill))
            if stroke != NONE: d.ellipse([cx - rx, cy - ry, cx + rx, cy + ry], outline=col(stroke))
        elif op == 0x22:
            a, b_, r = rd(p), rd(p + 2), rd(p + 4); st, cnt, th = data[p + 6], data[p + 7], data[p + 8]; p += 9
            pts = [(CX(a + int(r * math.cos(2 * math.pi * ((st + i) & 31) / 32))), CY(b_ + int(r * math.sin(2 * math.pi * ((st + i) & 31) / 32)))) for i in range(cnt + 1)]
            if stroke != NONE and cnt: d.line(pts, fill=col(stroke), width=max(1, min(8, th * w // vw)))
        elif op == 0x55: p += 1 + data[p]
        elif op == 0x50: p += 5 + data[p + 4]
        else: raise ValueError(hex(op))
    return im
