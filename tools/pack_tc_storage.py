#!/usr/bin/env python3
"""Flat EX-word toolchain: H:\*.EXE and TCPACK.IMG (SDK data + virtual directory).
TCPK uses NIMG directory entries. Offset zero aliases a flat H: executable;
nonzero offsets refer to immutable bytes inside the pack.
"""
import argparse
from pathlib import Path
import shutil
import struct

MAGIC = 0x5443504B
PACK = "TCPACK.IMG"
TOOLS = ("CC", "SH4CC", "SH4CPP", "SHLINK", "ASMSH", "TC", "NET", "ECHO", "RC", "OBJDUMP")
FILES = (PACK, *(name + ".EXE" for name in TOOLS))


def directory(raw):
    magic, count = struct.unpack_from(">II", raw)
    end = 8 + count * 64
    if magic != MAGIC or not 0 < count <= 512 or end > len(raw):
        raise ValueError("invalid TCPK directory")
    entries = {}
    for i in range(count):
        name, off, size = struct.unpack_from(">56sII", raw, 8+i*64)
        name = name.split(b"\0", 1)[0].decode("ascii")
        parts = name.split("\\")
        if len(parts) < 4 or parts[:2] != ["", "TC"] or any(
                not p or p in (".", "..") or len(p) > 47 for p in parts[2:]):
            raise ValueError(name)
        if name.lower() in entries:
            raise ValueError("duplicate " + name)
        if off == 0:
            if len(parts) != 4 or parts[2] != "BIN" or parts[3] not in FILES[1:] or not size:
                raise ValueError("invalid alias " + name)
        elif off < end or off % 32 or off + size > len(raw):
            raise ValueError("invalid data " + name)
        entries[name.lower()] = (off, size)
    return entries


def verify(folder):
    raw = (folder / PACK).read_bytes()
    entries = directory(raw)
    for tool in TOOLS:
        name = tool + ".EXE"
        off, size = entries["\\tc\\bin\\" + name.lower()]
        data = (folder / name).read_bytes()
        if off or len(data) != size or data[:2] != b"MZ" or len(data) < 64:
            raise ValueError("invalid external binary " + name)
        pe = struct.unpack_from("<I", data, 60)[0]
        if data[pe:pe+4] != b"PE\0\0" or struct.unpack_from("<H", data, pe+4)[0] != 0x1a8:
            raise ValueError("not native SH4BE " + name)
    for name in ("\\tc\\include\\stdio.h", "\\tc\\lib\\ntrt.rsp"):
        if name not in entries:
            raise ValueError("missing " + name)
    off, size = entries["\\tc\\lib\\ntrt.rsp"]
    for line in raw[off:off+size].decode("ascii").splitlines():
        if line.startswith("-l ") and line[3:].strip().lower() not in entries:
            raise ValueError("missing runtime " + line)
    return len(raw), len(entries), sum((folder / n).stat().st_size for n in FILES)


def build(source, out, header):
    out.mkdir(parents=True, exist_ok=True)
    inputs = []
    for p in sorted(source.rglob("*")):
        if not p.is_file():
            continue
        rel = p.relative_to(source)
        name = "\\TC\\" + "\\".join(rel.parts)
        data = p.read_bytes()
        alias = rel.parts[0] == "BIN"
        if alias:
            if len(rel.parts) != 2 or p.name not in FILES[1:]:
                raise ValueError(name)
            shutil.copyfile(p, out / p.name)
        inputs.append((name, data, alias))
    offset = 8 + 64 * len(inputs)
    table, body = bytearray(), bytearray()
    for name, data, alias in inputs:
        path = name.encode("ascii")
        if len(path) >= 56:
            raise ValueError(name)
        if alias:
            pos = 0
        else:
            body.extend(bytes(-(offset + len(body)) % 32))
            pos = offset + len(body)
            body.extend(data)
        table.extend(struct.pack(">56sII", path, pos, len(data)))
    (out / PACK).write_bytes(struct.pack(">II", MAGIC, len(inputs)) + table + body)
    size, count, total = verify(out)
    print(f"External TC: {count} files, pack {size} bytes, total {total} bytes")
    # Fake firmware test fixture: storage lives in the harness, outside the OS arena.
    header.write_text("\n".join(f'EXQ_FILE({i}, "{name}", "{name.lower()}")' for i, name in enumerate(FILES)) + "\n")


def main():
    p = argparse.ArgumentParser(description=__doc__)
    p.add_argument("source", type=Path)
    p.add_argument("out", type=Path)
    p.add_argument("header", type=Path)
    a = p.parse_args()
    build(a.source, a.out, a.header)


if __name__ == "__main__":
    main()
