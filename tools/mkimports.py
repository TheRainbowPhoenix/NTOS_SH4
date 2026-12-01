#!/usr/bin/env python3
"""Write import thunks for the symbols a set of objects leaves undefined and
a module exports.  usage: mkimports.py nm out.S exports.def obj..."""
import subprocess
import sys

def main(nm, out, exports, *objects):
    wanted = set()
    for line in open(exports):
        line = line.strip()
        if line.startswith("SYSCALL("):
            wanted.add(line[8:line.index(",")])
        elif line and line[0] not in "/#;*":
            wanted.add(line)
    undefined, defined = set(), set()
    for line in subprocess.check_output([nm, *objects], text=True).splitlines():
        part = line.split()
        if len(part) == 2 and part[0] == "U":
            undefined.add(part[1])
        elif len(part) == 3:
            defined.add(part[2])
    names = sorted(n for n in undefined - defined if n.lstrip("_") in wanted or n in wanted)
    with open(out, "w") as f:
        for n in names:
            plain = n[1:] if n not in wanted else n
            f.write(f"\t.text\n\t.balign 4\n\t.global {n}\n{n}:\n"
                    f"\tmov.l 1f,r0\n\tmov.l @r0,r0\n\tjmp @r0\n\tnop\n"
                    f"\t.balign 4\n1:\t.long __imp_{plain}\n"
                    f"\t.section .idata,\"aw\"\n\t.balign 4\n\t.global __imp_{plain}\n"
                    f"__imp_{plain}:\n\t.long 0\n")
    print(len(names))

if __name__ == "__main__":
    main(*sys.argv[1:])
