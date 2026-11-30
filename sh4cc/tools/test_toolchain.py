#!/usr/bin/env python3
"""Checks the object / linker / EDL pipeline (called by `make test`).

Optional parts: GNU binutils for SH (interop), and RuK (set RUK=/path/to/RuK, ewxord branch)
to run the on-device tools: sh4cc.edl, shlink.edl and asmsh.edl.
"""
import os
from pathlib import Path
import shutil
import struct
import subprocess
import sys

ROOT = Path(__file__).resolve().parent.parent
BUILD = ROOT / "build"
HELLO = '''int write(int fd, char *buffer, int count);
const char *words[2] = {"hello ", "from the device pipeline\\n"};
int main(void) {
  int i; for (i = 0; i < 2; i++) { int n = 0; while (words[i][n]) n++; write(1, (char *)words[i], n); }
  return 0;
}
'''


def run(*command, **options):
    return subprocess.run([str(c) for c in command], cwd=ROOT, check=True,
                          capture_output=True, **options).stdout


def passed(text):
    print("PASS " + text)


def check_edl(path):
    """the structural rules of Edelweiss exword/elf.c"""
    data = path.read_bytes()
    word = lambda at: struct.unpack_from(">I", data, at)[0]
    half = lambda at: struct.unpack_from(">H", data, at)[0]
    assert data[:7] == b"\x7fELF\x01\x02\x01" and half(16) == 2 and half(18) == 42
    entry, phoff, shoff = word(24), word(28), word(32)
    kind, offset, address, _, filesz, memsz, flags, align = struct.unpack_from(">8I", data, phoff)
    assert kind == 1 and flags & 1 and (address - offset) % align == 0
    assert address <= entry < address + filesz and not entry & 1
    sections = [struct.unpack_from(">10I", data, shoff + 40 * i) for i in range(half(48))]
    names = sections[half(50)]
    table = {data[names[4] + s[0]:].split(b"\0")[0]: s for s in sections}
    magic, base, length = struct.unpack_from(">3I", data, table[b".edl.reloc"][4])
    assert magic == 0x45445231 and base == address and length == 0xF0000 and memsz <= length
    count = 0
    for s in sections:
        if s[1] == 4:
            for at in range(s[4], s[4] + s[5], 12):
                place = word(at)
                assert not place & 3 and address <= place <= address + filesz - 4
                assert base <= word(offset + place - address) <= base + length
                count += 1
    assert 0 < count <= 65536
    return memsz


def main():
    BUILD.mkdir(exist_ok=True)
    run("make", "-s", "build/simrt.obj", "edl")
    for tool in ("sh4cc", "shlink", "asmsh"):
        passed(f"{tool}.edl is loadable, {check_edl(BUILD / (tool + '.edl')) // 1024} KB of 960 KB")

    # assembler objects (sections, imports, exports, relocations) linked with C
    run("./asmsh_lite", "tests/obj_asm.src", "-object", "build/obj_asm.obj")
    run("./sh4cc", "tests/obj_main.c", "-o", "build/obj_main.obj")
    link = ("./shlink", "-f", "bin", "-e", "_sim_start", "-o", "build/obj.bin",
            "build/simrt.obj", "build/obj_main.obj", "build/obj_asm.obj")
    run(*link)
    expected = b"31\n121\ngo\n120\n"
    assert run("./sh4sim", "build/obj.bin") == expected
    passed("asmsh -object output linked with C objects")

    # the tools built by sh4cc, running on the simulator, must produce the same files
    run("./shlink", "-f", "bin", "-e", "_sim_start", "-o", "build/asmsh.bin",
        "build/simrt.obj", "build/asmsh.obj")
    run("./sh4sim", "build/asmsh.bin", "tests/obj_asm.src", "-object", "build/obj_asm2.obj")
    assert (BUILD / "obj_asm.obj").read_bytes() == (BUILD / "obj_asm2.obj").read_bytes()
    run("./asmsh_lite", "examples/dot.src", "-o", "build/dot.host")
    run("./sh4sim", "build/asmsh.bin", "examples/dot.src", "-o", "build/dot.sh4")
    assert (BUILD / "dot.host").read_bytes() == (BUILD / "dot.sh4").read_bytes()
    passed("asmsh on SH4 == asmsh on the PC (object and flat)")
    run("./shlink", "-f", "bin", "-e", "_sim_start", "-o", "build/shlink.bin",
        "build/simrt.obj", "build/shlink.obj")
    run("./shlink", "-o", "build/host.edl", "build/edlrt.obj", "build/obj_main.obj", "build/obj_asm.obj")
    run("./sh4sim", "build/shlink.bin", "-o", "build/sh4.edl", "build/edlrt.obj",
        "build/obj_main.obj", "build/obj_asm.obj")
    assert (BUILD / "host.edl").read_bytes() == (BUILD / "sh4.edl").read_bytes()
    check_edl(BUILD / "host.edl")
    passed("shlink on SH4 == shlink on the PC")

    if shutil.which("sh4-linux-gnu-ld"):
        run("sh4-linux-gnu-ld", "-EB", "-Ttext=0x8c000000", "-e", "_sim_start", "-o", "build/gnu.elf",
            "build/simrt.obj", "build/obj_main.obj", "build/obj_asm.obj")
        run("sh4-linux-gnu-objcopy", "-O", "binary", "--set-section-flags", ".bss=alloc,load,contents",
            "--set-section-flags", "B=alloc,load,contents", "build/gnu.elf", "build/gnu.bin")
        assert run("./sh4sim", "build/gnu.bin") == expected
        passed("GNU ld accepts the objects")
    else:
        print("SKIP GNU ld interop (sh4-linux-gnu-ld not installed)")

    ruk = os.environ.get("RUK")
    if not ruk or not (Path(ruk) / "ruk" / "jcore" / "edl.py").exists():
        print("SKIP RuK pipeline (set RUK=/path/to/RuK with the ewxord branch)")
        return 0
    sys.path[:0] = [str(ROOT / "tools"), ruk]
    import io
    from ruk_edl import run_payload

    work = BUILD / "device"
    shutil.rmtree(work, ignore_errors=True)
    work.mkdir()
    for name in ("sh4cc.edl", "shlink.edl", "asmsh.edl", "edlrt.obj"):
        shutil.copy(BUILD / name, work / name)
    (work / "hello.c").write_text(HELLO)
    for name in ("obj_asm.src", "obj_main.c"):
        shutil.copy(ROOT / "tests" / name, work / name)

    def device(program, *args, menu=False):
        output = io.StringIO()
        status, _ = run_payload(work / program, args, menu=menu, output=output)
        assert status == 0, (program, output.getvalue())
        return output.getvalue()

    device("sh4cc.edl", "hello.c", "-o", "hello.obj")
    device("shlink.edl", "-o", "hello.edl", "edlrt.obj", "hello.obj")
    assert device("hello.edl", "x") == "hello from the device pipeline\n"
    passed("RuK: sh4cc.edl -> shlink.edl -> run")
    device("asmsh.edl", "obj_asm.src", "-object", "obj_asm.obj")
    device("sh4cc.edl", "obj_main.c", "-o", "obj_main.obj")
    device("shlink.edl", "-o", "mixed.edl", "edlrt.obj", "obj_main.obj", "obj_asm.obj")
    assert device("mixed.edl", "x") == expected.decode()
    passed("RuK: asmsh.edl + sh4cc.edl -> shlink.edl -> run")
    (work / "sh4cc.arg").write_text("-o menu.obj hello.c\n")
    device("sh4cc.edl", menu=True)
    assert (work / "menu.obj").read_bytes() == (work / "hello.obj").read_bytes()
    passed("RuK: arguments from sh4cc.arg (menu start, no shell)")
    return 0


if __name__ == "__main__":
    sys.exit(main())
