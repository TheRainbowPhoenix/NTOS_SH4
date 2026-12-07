#!/usr/bin/env python3
"""mkstrip.py DST.bmp -- draw the 16x16 cell strip used by CCDEMO and Fileman (toolbar, tree and list images).
Cells: 0 new, 1 open, 2 save, 3 cut, 4 copy, 5 paste, 6 undo, 7 help, 8 folder, 9 file, 10 drive, 11 exe, 12 text, 13 up, 14 open folder, 15 cd."""
import sys
from PIL import Image, ImageDraw

T = (192, 192, 192)          # transparent
PAL = [T, (0, 0, 0), (255, 255, 255), (128, 128, 128), (223, 223, 223), (200, 0, 0), (128, 0, 0), (255, 255, 0),
       (190, 160, 0), (0, 0, 200), (0, 0, 128), (0, 255, 255), (0, 150, 0), (0, 90, 0), (255, 128, 0), (160, 100, 40)]

def cell(i):
    im = Image.new('RGB', (16, 16), T)
    d = ImageDraw.Draw(im)
    K, W, G, L = (0, 0, 0), (255, 255, 255), (128, 128, 128), (223, 223, 223)
    Y, YD, B, BD, R, RD, GR = (255, 255, 0), (190, 160, 0), (0, 0, 200), (0, 0, 128), (200, 0, 0), (128, 0, 0), (0, 150, 0)
    def page(x0, y0, x1, y1, fold=True):
        d.rectangle([x0, y0, x1, y1], fill=W, outline=K)
        if fold:
            d.polygon([(x1 - 4, y0), (x1, y0 + 4), (x1 - 4, y0 + 4)], fill=L, outline=K)
    if i == 0: page(3, 1, 12, 14)
    elif i == 1:
        d.rectangle([1, 4, 6, 6], fill=Y, outline=K); d.rectangle([1, 6, 13, 13], fill=Y, outline=K); d.polygon([(4, 8), (15, 8), (13, 13), (2, 13)], fill=YD, outline=K)
    elif i == 2:
        d.rectangle([1, 1, 14, 14], fill=BD, outline=K); d.rectangle([4, 1, 11, 6], fill=W, outline=K); d.rectangle([4, 9, 11, 14], fill=L, outline=K); d.rectangle([8, 11, 9, 13], fill=K)
    elif i == 3:
        d.line([(4, 1), (9, 9)], fill=K); d.line([(11, 1), (6, 9)], fill=K); d.ellipse([2, 9, 6, 13], outline=R); d.ellipse([8, 9, 12, 13], outline=R)
    elif i == 4:
        page(2, 1, 9, 10); page(6, 5, 13, 14)
    elif i == 5:
        d.rectangle([2, 3, 12, 14], fill=(160, 100, 40), outline=K); d.rectangle([5, 1, 9, 4], fill=G, outline=K); page(6, 7, 13, 15, False)
    elif i == 6:
        d.arc([2, 3, 13, 14], 200, 90, fill=B); d.arc([3, 4, 12, 13], 200, 90, fill=B); d.polygon([(0, 5), (6, 2), (5, 8)], fill=B)
    elif i == 7:
        d.ellipse([1, 1, 14, 14], fill=Y, outline=K); d.arc([5, 3, 11, 8], 180, 90, fill=K); d.line([(8, 7), (8, 9)], fill=K); d.point((8, 11), fill=K)
    elif i == 8 or i == 14:
        d.rectangle([1, 3, 6, 5], fill=Y, outline=K); d.rectangle([1, 5, 14, 13], fill=Y, outline=K)
        if i == 14: d.polygon([(4, 8), (15, 8), (13, 13), (2, 13)], fill=YD, outline=K)
    elif i == 9: page(3, 1, 12, 14)
    elif i == 10:
        d.rectangle([1, 6, 14, 12], fill=L, outline=K); d.rectangle([1, 9, 14, 12], fill=G, outline=K); d.point((12, 10), fill=GR)
    elif i == 11:
        d.rectangle([1, 2, 14, 13], fill=W, outline=K); d.rectangle([1, 2, 14, 4], fill=BD); d.rectangle([3, 7, 8, 11], fill=B)
    elif i == 12:
        page(3, 1, 12, 14)
        for y in (6, 8, 10, 12): d.line([(5, y), (10, y)], fill=G)
    elif i == 13:
        d.polygon([(8, 1), (14, 8), (10, 8), (10, 14), (6, 14), (6, 8), (2, 8)], fill=GR, outline=K)
    elif i == 15:
        d.ellipse([1, 1, 14, 14], fill=L, outline=K); d.ellipse([6, 6, 9, 9], fill=T, outline=K)
    return im

def main(dst):
    n = 16
    strip = Image.new('RGB', (16 * n, 16), T)
    for i in range(n): strip.paste(cell(i), (i * 16, 0))
    pal = Image.new('P', (1, 1))
    flat = []
    for c in PAL: flat += list(c)
    pal.putpalette(flat + [0] * (768 - len(flat)))
    q = strip.quantize(palette=pal, dither=Image.NONE)
    q.save(dst, 'BMP')

if __name__ == '__main__': main(sys.argv[1])
