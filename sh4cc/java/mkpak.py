#!/usr/bin/env python3
"""mkpak.py OUT.PAK CLASSDIR: pack every .class under CLASSDIR into one archive the VM and sh4jc read.
Layout (big endian): "JPK1", u32 count, u32 index size; index entries: u8 name length, name (the class name with
slashes, no .class), u32 offset, u32 size; then the class files. One file instead of ~300 saves a directory
entry (and a 56-byte name limit) per class on the device image, and a lookup is one seek."""
import os, struct, sys

def main(out, root):
    items = []
    for d, _, names in os.walk(root):
        for n in names:
            if n.endswith(".class"):
                p = os.path.join(d, n)
                items.append((os.path.relpath(p, root)[:-6].replace(os.sep, "/"), open(p, "rb").read()))
    items.sort()
    index = b"".join(bytes([len(n)]) + n.encode("ascii") + b"\0\0\0\0\0\0\0\0" for n, _ in items)
    off = 12 + len(index)
    ent = b""
    for n, data in items:
        ent += bytes([len(n)]) + n.encode("ascii") + struct.pack(">II", off, len(data))
        off += len(data)
    with open(out, "wb") as f:
        f.write(b"JPK1" + struct.pack(">II", len(items), len(ent)) + ent)
        for _, data in items:
            f.write(data)
    print("%s: %d classes, %d bytes" % (out, len(items), off))

if __name__ == "__main__":
    main(*sys.argv[1:3])
