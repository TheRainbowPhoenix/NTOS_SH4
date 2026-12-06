#!/usr/bin/env python3
"""Run the Java test programs on ExQlem (compile with sh4jc, run with java) and record the memory 'used' after each:
a number that keeps growing from test to test is a leak.   usage: exq_java.py exqfull.elf out_dir [Test ...]"""
import os, re, subprocess, sys, time
sys.path.insert(0, os.path.dirname(__file__))
from exq import ExQ

def ocr(path):
    from PIL import Image
    im = Image.open(path).convert("L").resize((528 * 3, 320 * 3), Image.LANCZOS)
    im = im.point(lambda v: 0 if v > 90 else 255)           # white text on black -> black on white
    im.save(path + ".o.png")
    return subprocess.run(["tesseract", path + ".o.png", "-", "--psm", "6"], capture_output=True, text=True).stdout

def mem(q, tag, out):
    q.line("cls", 1); q.line("mem", 1); q.wait(2)
    p = os.path.join(out, tag + "_mem.png"); q.shot(p)
    t = ocr(p)
    m = re.search(r"(\d+)\s*KiB\s*used", t); f = re.search(r"(\d+)\s*KiB\s*free", t)
    return (int(m.group(1)) if m else None, int(f.group(1)) if f else None)

def main():
    elf, out = sys.argv[1], sys.argv[2]
    os.makedirs(out, exist_ok=True)
    tests = sys.argv[3:] or ["T01Basics", "T02Classes", "T03Enums", "T04Control", "T05Generics", "T06Misc", "T07EnumBody",
                             "T09Math", "T10Imports", "T11Collections", "T12IO", "T13Natives", "T14Big", "T15Reflect",
                             "T16Proc", "T17Nio", "T18Net", "T19Uri"]
    q = ExQ(elf); q.wait(8)
    q.line("cd \\tc\\examples\\java", 1)
    base = mem(q, "base", out); print("base", base, flush=True)
    for t in tests:
        q.line("cls", 1); q.line("sh4jc %s.java" % t, 1); q.wait(25)
        q.line("java %s" % t, 1); q.wait(25)
        p = os.path.join(out, t + ".png"); q.shot(p)
        print(t, mem(q, t, out), flush=True)
    q.close()

if __name__ == "__main__":
    main()
