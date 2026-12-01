#!/usr/bin/env python3
"""EX-word add-in: a 128-byte header, the text image, the data image.
The header bytes are those elf2d01 writes; the module name is at offset 16.
usage: mkd01.py out.d01 module text.bin data.bin"""
import sys

def main(out, module, text, data):
    header = bytearray(128)
    header[0:16] = b"CASIODICPLUGIN10"
    name = module.encode("ascii")
    assert len(name) <= 6
    header[16:16 + len(name)] = name
    header[32:48] = bytes([1, 0, 0, 0, 0, 0, 0, 0, 0x4C, 0x30, 0x30, 0x30, 0x70, 0, 0, 0])
    header[48:56] = bytes([0x74, 0, 0, 0, 0, 0, 0x80, 0])
    body = open(text, "rb").read() + open(data, "rb").read()
    assert len(body) <= 0x1FF80, "add-in too large: %d bytes" % len(body)
    open(out, "wb").write(bytes(header) + body)
    print("%s: %d bytes" % (out, 128 + len(body)))

if __name__ == "__main__":
    main(*sys.argv[1:])
