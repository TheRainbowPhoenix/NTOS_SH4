# (C) Phoebe, part of the SH-Compiler Toolchain. Please refer to the parent LICENSE for usage rights.

"""Check the listing against the object and assemble its source column."""

from pathlib import Path
import re
import subprocess


def run(*args):
    return subprocess.check_output(args)


probe = Path("build/list.c")
probe.write_text("""__asm__ void probe(void)
{
    "loop: mov.l @(pool,pc),r2"
    "mov.w @r2,r2"
    "extu.w r2,r2"
    "mov #-8,r1"
    "shad r1,r2"
    "mov #16,r1"
    "cmp/ge r1,r2"
    "bt loop"
    "mov.l @(next,pc),r2"
    "rts"
    "nop"
    ".align 4"
    "pool: .data.l H'0009000B"
    "next: .data.l H'A441001C"
    ".data.w H'0009"
}
""")
obj = Path("build/list.o")
lis = Path("build/list.lis")
run("./sh4cc", probe, "-o", obj)
original = obj.read_bytes()
args = [probe, "-o", obj, "-list", lis]
run("./sh4cc", *args)
assert original == obj.read_bytes()
text = lis.read_text()
run("build/sh4sim", "build/sh4cc.bin", *args)
assert text == lis.read_text() and original == obj.read_bytes()

lines = text.splitlines()[4:]
source = [line[41:].strip() for line in lines]
assert source[5:15] == [
    "MOV.L @(L0018,PC),R2", "MOV.W @R2,R2", "EXTU.W R2,R2",
    "MOV #-8,R1", "SHAD R1,R2", "MOV #16,R1", "CMP/GE R1,R2",
    "BT L0000", "MOV.L @(L001C,PC),R2", "RTS",
]
assert ".DATA.L H'0009000B" in source and ".DATA.W H'0009" in source
code = bytes.fromhex("".join(line[15:23] for line in lines))
assert code in original

src = Path("build/list.src")
src.write_text("\n".join(source) + "\n")
binary = Path("build/list.bin")
listing = run("./asmsh_lite", "-list", src, "-o", binary)
assert binary.read_bytes() == code
assert re.search(rb"0000000E 89F7\s+\d+\s+BT L0000", listing)

run("./sh4cc", "-Iexamples", "examples/hello.c", "-list", lis, "-o", obj)
assert ".DATA.L _say_line" in lis.read_text()
print("PASS listings")
