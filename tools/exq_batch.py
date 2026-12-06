#!/usr/bin/env python3
"""Run a list of shell commands on ExQlem, one screenshot each, and flag lines that look like failures.
usage: exq_batch.py exq.elf out_dir cwd 'cmd[@wait]' ...      (wait in seconds, default 30)"""
import os, re, subprocess, sys
sys.path.insert(0, os.path.dirname(__file__))
from exq import ExQ
from exq_java import ocr

def main():
    elf, out, cwd = sys.argv[1:4]
    os.makedirs(out, exist_ok=True)
    q = ExQ(elf); q.wait(8)
    q.line("cd " + cwd, 1)
    for i, c in enumerate(sys.argv[4:]):
        cmd, _, w = c.partition("@")
        q.line("cls", 1); q.line(cmd, 1); q.wait(int(w or 30))
        p = os.path.join(out, "%02d.png" % i); q.shot(p)
        t = ocr(p)
        bad = [l for l in t.splitlines() if re.search(r"error|cannot|fail|not (found|recog)|exception|STOP|out of mem", l, re.I)]
        print("%02d %-40s %s" % (i, cmd, "FLAG " + " | ".join(bad[:3]) if bad else "ok"), flush=True)
    q.close()

if __name__ == "__main__":
    main()
