#!/usr/bin/env python3
"""Neptune logo as SVF: a flat planet with banded shading, a tilted ring and a moon; sharp edges, dark 1px outline."""
import math, sys
sys.path.insert(0, __file__.rsplit('/', 1)[0])
from svf import Svf, render

def ring_pts(cx, cy, rx, ry, tilt, a0, a1, n):
    pts = []
    t = math.radians(tilt)
    for i in range(n + 1):
        a = math.radians(a0 + (a1 - a0) * i / n)
        x, y = rx * math.cos(a), ry * math.sin(a)
        pts.append((round(cx + x * math.cos(t) - y * math.sin(t)), round(cy + x * math.sin(t) + y * math.cos(t))))
    return pts

def build():
    s = Svf(32, 32)
    s.colors(None, '#0b1f4a')                  # back half of the ring (behind the planet)
    for a, b in zip(*[iter(range(0))]*2): pass
    back = ring_pts(16, 17, 15, 5, -22, 180, 360, 14)
    s.colors(None, '#a8c8f0')
    for p, q in zip(back, back[1:]): s.line(p[0], p[1], q[0], q[1], 2)
    s.colors('#1e6fd0', '#0b1f4a'); s.circle(16, 16, 10)                    # planet
    s.colors('#4fa3f2', None)                                              # light band, upper left
    s.poly([(9, 11), (13, 8), (19, 7), (24, 9), (22, 11), (16, 10), (11, 13)])
    s.colors('#14509f', None)                                              # shade band, lower right
    s.poly([(10, 21), (17, 20), (24, 17), (24, 20), (20, 24), (14, 25)])
    s.colors(None, '#0b1f4a'); s.circle(16, 16, 10)                         # crisp outline over the bands
    front = ring_pts(16, 17, 15, 5, -22, 0, 180, 14)
    s.colors(None, '#0b1f4a')
    for p, q in zip(front, front[1:]): s.line(p[0], p[1], q[0], q[1], 4)
    s.colors(None, '#f4f8ff')
    for p, q in zip(front, front[1:]): s.line(p[0], p[1], q[0], q[1], 2)
    s.colors('#ffe27a', '#0b1f4a'); s.circle(26, 6, 2)                       # the moon
    return s.end()

if __name__ == '__main__':
    d = build()
    open(sys.argv[1] if len(sys.argv) > 1 else '/tmp/logo.svf', 'wb').write(d)
    print(len(d), 'bytes')
    sheet = Image = None
    from PIL import Image
    sheet = Image.new('RGBA', (330, 130), (192, 192, 192, 255))
    for x, sz in ((4, 96), (110, 48), (166, 32), (204, 16)):
        im = render(d, sz, sz); sheet.paste(im, (x, 4), im)
    sheet = sheet.resize((660, 260), Image.NEAREST); sheet.save('/tmp/logo.png')
