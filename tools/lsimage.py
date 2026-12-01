#!/usr/bin/env python3
"""List or unpack a NEPTUNE.IMG (works on Windows, Linux, macOS).
usage: lsimage.py NEPTUNE.IMG              list the files
       lsimage.py NEPTUNE.IMG out-folder   unpack them into out-folder"""
import os
import struct
import sys

def read(path):
    data = open(path, "rb").read()
    for order in (">", "<"):                # the host simulator's is little-endian
        if len(data) >= 8 and struct.unpack_from(order + "I", data)[0] == 0x4E494D47:
            break
    else:
        sys.exit("%s: not a Neptune image" % path)
    count = struct.unpack_from(order + "I", data, 4)[0]
    for i in range(count):
        name, offset, size = struct.unpack_from(order + "56sII", data, 8 + 64 * i)
        yield name.split(b"\0")[0].decode("ascii"), data[offset:offset + size]

def main(args):
    if len(args) not in (1, 2):
        sys.exit(__doc__)
    total = 0
    for name, body in read(args[0]):
        total += len(body)
        print("%8d  %s" % (len(body), name))
        if len(args) == 2:
            parts = [p for p in name.split("\\") if p]
            if any(p in (".", "..") or "/" in p or ":" in p for p in parts):
                sys.exit("unsafe path in image: %r" % name)
            target = os.path.join(args[1], *parts)
            os.makedirs(os.path.dirname(target), exist_ok=True)
            with open(target, "wb") as f:
                f.write(body)
    print("%8d  bytes in files" % total)

if __name__ == "__main__":
    main(sys.argv[1:])
