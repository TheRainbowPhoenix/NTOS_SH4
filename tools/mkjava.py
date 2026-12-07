#!/usr/bin/env python3
"""A cup of coffee for JB32, as SVF."""
import sys
sys.path.insert(0, __file__.rsplit('/', 1)[0])
from svf import Svf, render
s = Svf(32, 32)
s.colors('#ffffff', '#0b1f4a'); s.ellipse(3, 25, 26, 30)        # saucer
s.colors('#e9eef7', '#0b1f4a'); s.poly([(5, 12), (22, 12), (21, 24), (6, 24)])   # cup
s.colors(None, '#0b1f4a'); s.circle(24, 17, 4); s.circle(24, 17, 2)           # handle
s.colors('#d9302c', None); s.rect(6, 13, 21, 16)                          # red band
s.colors(None, '#c0392b'); s.line(10, 9, 9, 6, 2); s.line(14, 9, 13, 5, 2); s.line(18, 9, 17, 6, 2)   # steam
d = s.end()
render(d, 32, 32).save('/tmp/jb32.png' if len(sys.argv) < 2 else sys.argv[1])
