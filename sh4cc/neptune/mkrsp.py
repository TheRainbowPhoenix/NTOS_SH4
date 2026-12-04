#!/usr/bin/env python3
"""mkrsp.py out.rsp obj...: the shlink response file that links a program with the Neptune runtime.
Runtime objects are passed with -l, so a program may define its own strupr, itoa, ... and win."""
import sys
out, objs = sys.argv[1], sys.argv[2:]
with open(out, "w", newline="") as f:
    f.write("-f exe -e _ntos_entry\r\n")
    f.write("\r\n".join("-l \\TC\\LIB\\%s.obj" % o for o in objs) + "\r\n")
