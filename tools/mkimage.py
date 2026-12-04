#!/usr/bin/env python3
"""NEPTUNE.IMG: header, directory, file data.
usage: mkimage.py [--le] out.img imagepath=hostfile ... [--tree \\IMAGE\\DIR=hostdir]  (a whole folder)"""
import os
import struct
import sys

def main(args):
    order = ">"
    if args[0] == "--le":                   # host simulator
        order, args = "<", args[1:]
    out, pairs = args[0], []
    rest = args[1:]
    while rest:
        a = rest.pop(0)
        if a == "--tree":
            prefix, folder = rest.pop(0).split("=", 1)
            for root, _, names in sorted(os.walk(folder)):
                for n in sorted(names):
                    host = os.path.join(root, n)
                    rel = os.path.relpath(host, folder).replace(os.sep, "\\")
                    pairs.append([prefix.rstrip("\\") + "\\" + rel, host])
        else:
            pairs.append(a.split("=", 1))
    files = [(p.replace("/", "\\"), open(h, "rb").read()) for p, h in pairs]
    offset = 8 + 64 * len(files)
    directory, body = b"", b""
    for path, data in files:
        pad = -(offset + len(body)) % 32
        body += bytes(pad)
        raw = path.encode("ascii")
        assert len(raw) < 56, path
        directory += struct.pack(order + "56sII", raw, offset + len(body), len(data))
        body += data
    open(out, "wb").write(struct.pack(order + "II", 0x4E494D47, len(files)) + directory + body)

if __name__ == "__main__":
    main(sys.argv[1:])
