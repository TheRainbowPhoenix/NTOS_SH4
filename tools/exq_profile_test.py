#!/usr/bin/env python3
"""Native compiler smoke on bounded ExQlem RAM, with synthetic firmware FS."""
import argparse
import json
import os
from pathlib import Path
import re
import struct
import time

NAMES = ("BOOT", "SH4CC", "SHLINK", "P1", "RUN1", "CC", "P2", "TC", "MEM", "LOW")
REQUIRED = ("CC", "SH4CC", "SH4CPP", "SHLINK", "ASMSH", "TC", "NET", "ECHO")


def verify_image(path):
    raw = path.read_bytes()
    magic, count = struct.unpack_from(">II", raw)
    assert magic == 0x4e494d47 and len(raw) <= 0x140000
    names = {}
    for i in range(count):
        name, off, size = struct.unpack_from(">56sII", raw, 8 + i*64)
        name = name.split(b"\0", 1)[0].decode("ascii").lower()
        assert size and off + size <= len(raw), name
        names[name] = raw[off:off+size]
    for tool in REQUIRED:
        key = "\\tc\\bin\\" + tool.lower() + ".exe"
        data = names[key]
        assert data[:2] == b"MZ", key
        pe = struct.unpack_from("<I", data, 60)[0]
        assert data[pe:pe+4] == b"PE\0\0"
        assert struct.unpack_from("<H", data, pe+4)[0] == 0x1a8, key
    assert "\\tc\\include\\stdio.h" in names
    rsp = names["\\tc\\lib\\ntrt.rsp"].decode("ascii")
    for line in rsp.splitlines():
        if line.startswith("-l "):
            name = line[3:].strip().strip('"').lower()
            assert name in names, name
    return len(raw)


def main():
    p = argparse.ArgumentParser(description=__doc__)
    for arg in ("qemu", "elf", "image", "out"):
        p.add_argument("--"+arg, type=Path, required=True)
    p.add_argument("--ram", type=int, choices=(8, 16), required=True)
    a = p.parse_args()
    a.out.mkdir(parents=True, exist_ok=True)
    out = a.out.resolve()
    mailbox = 0xAC000000 + (a.ram << 20) - 0x10000
    os.environ["EXQ_QEMU"] = str(a.qemu.resolve())
    os.environ["EXQ_TEST_MAILBOX"] = hex(mailbox)
    from exq import ExQ
    report = {"ram_mib": a.ram, "model": "XD-A8500" if a.ram == 8 else "XD-D6600",
              "host_bridge": "synthetic", "arena_bytes": 3 << 20, "guest_results": {}}
    q = None
    try:
        report["image_bytes"] = verify_image(a.image)
        q = ExQ(str(a.elf.resolve()), extra=("-m", str(a.ram) + "M"),
                log=str(out / "qemu.log"))
        mtree = q.hmp("info mtree", .5).decode("ascii", "replace")
        (out / "memory-map.txt").write_text(mtree)
        mapped = {(int(x, 16), int(y, 16)) for x, y in re.findall(
            r"(?im)([0-9a-f]{8,16})-([0-9a-f]{8,16})[^\r\n]*:\s*exword\.ram\s*$", mtree)}
        expected = (0x0c000000, 0x0c000000 + (a.ram << 20) - 1)
        if mapped != {expected}:
            raise RuntimeError(f"strict physical RAM check failed: {mapped!r}; expected {expected!r}")
        report["physical_ram_verified"] = True

        def read(name):
            address = mailbox + 0x200 + NAMES.index(name)*0x100
            data = q.read_mem(address, 256)
            length = struct.unpack_from(">I", data)[0]
            if length > 252:
                raise RuntimeError(f"invalid evidence length: {name} {length}")
            return data[4:4+length].decode("ascii", "replace").strip()

        def wait(name, expected=None, seconds=100):
            deadline = time.monotonic() + seconds
            while time.monotonic() < deadline:
                value = read(name)
                if value:
                    report["guest_results"][name] = value
                    (out / (name + ".txt")).write_text(value + "\n")
                    if expected is not None and value != expected:
                        raise RuntimeError(f"{name}: expected {expected!r}, got {value!r}")
                    return value
                time.sleep(.5)
            raise TimeoutError(f"no guest evidence: {name}")

        def status(command, label):
            q.line(command, .3)
            q.line("echo %ERRORLEVEL% > H:\\" + label + ".TXT", .3)
            wait(label, "0")

        q.wait(12)
        q.line(r"echo READY > H:\BOOT.TXT")
        wait("BOOT", "READY")
        q.line(r"mem > H:\MEM.TXT")
        wait("MEM")
        q.line(r"copy H:\PROBE.C C:\PROBE.C")
        q.line(r"copy H:\PROBE2.C C:\PROBE2.C")
        q.line("cd C:\\")
        status(r"sh4cc -I \TC\INCLUDE PROBE.C -o PROBE.OBJ", "SH4CC")
        status(r"shlink @\TC\LIB\NTRT.RSP -o PROBE.EXE PROBE.OBJ", "SHLINK")
        status("PROBE.EXE", "RUN1")
        wait("P1", "EXQ_RESULT=42")
        status("cc -r PROBE2.C", "CC")
        wait("P2", "EXQ_RESULT=42")
        q.line("tc PROBE.C", 3)
        q.shot(str(out / "tc.png"))
        q.send("\x18")
        q.line(r"echo %ERRORLEVEL% > H:\TC.TXT", 1)
        wait("TC", "0")
        q.line(r"mem -l > H:\LOW.TXT")
        wait("LOW")
        q.shot(str(out / "final.png"))
        report["pass"] = True
        print(json.dumps(report, indent=2))
    except BaseException as e:
        report["pass"] = False
        report["error"] = repr(e)
        if q:
            try:
                q.shot(str(out / "failure.png"))
            except Exception:
                pass
        raise
    finally:
        if q:
            try:
                (out / "qemu.stderr").write_bytes((Path(q.dir) / "stderr.txt").read_bytes())
            finally:
                q.close()
        (out / "report.json").write_text(json.dumps(report, indent=2) + "\n")


if __name__ == "__main__":
    main()
