#!/usr/bin/env python3
"""NEPTUNE.IMG: header, directory, file data.
usage: mkimage.py [--le] out.img imagepath=hostfile ..."""
import struct
import sys

def main(args):
    order = ">"
    if args[0] == "--le":                   # host simulator
        order, args = "<", args[1:]
    out, pairs = args[0], [a.split("=", 1) for a in args[1:]]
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
