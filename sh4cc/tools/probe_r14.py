#!/usr/bin/env python3
"""Settles the two vectors SH4CC does not match. Run on the PC that has asmsh.exe:

    python probe_r14.py C:\\path\\to\\asmsh.exe

The sweep recorded `MOV.W @(sw_lit_w,PC),R14` as 9E00 0009 and `MOV.L @(sw_lit_l,PC),R14`
as DE00 0009 (two words), while every other register gave one word. This assembles each
register alone, followed by a marker instruction, so a real extra NOP is visible.
Send back the whole output.
"""
from pathlib import Path
import re
import subprocess
import sys
import tempfile

LINE = re.compile(r"^\s*\d+\s+[0-9A-F]{8}\s+([0-9A-F]{4,8})\s+\d+\s+(.*)$")


def source(cpu, size, register):
    label = "sw_lit_w" if size == "W" else "sw_lit_l"
    data = "\t.DATA.W H'1234" if size == "W" else "\t.DATA.L H'12345678"
    return "\n".join([
        f"\t.CPU {cpu}",
        "\t.SECTION P,CODE,ALIGN=4",
        f"\tMOV.{size} @({label},PC),R{register}",
        "\tCLRT",                       # marker 0008: a NOP before it came from the instruction
        "\tRTS",
        "\tNOP",
        "\t.ALIGN 4",
        f"{label}:",
        data,
        "\t.END", ""])


def main():
    if len(sys.argv) != 2:
        print(__doc__)
        return 2
    with tempfile.TemporaryDirectory() as folder:
        folder = Path(folder)
        for cpu in ("SH4ALDSP", "SH4A", "SH4"):
            for size in "WL":
                for register in range(16):
                    name = f"{cpu}_{size}{register}"
                    (folder / f"{name}.src").write_text(source(cpu, size, register))
                    run = subprocess.run(
                        [sys.argv[1], "-Nologo", f"-CPU={cpu}", f"-List={name}.lis",
                         f"-Object={name}.obj", f"{name}.src"],
                        cwd=folder, capture_output=True, text=True)
                    listing = folder / f"{name}.lis"
                    rows = []
                    if listing.exists():
                        for line in listing.read_text(errors="replace").splitlines():
                            match = LINE.match(line)
                            if match:
                                rows.append(f"{match[1]} {match[2].strip()}")
                    print(f"{name}: " + (" | ".join(rows[:3]) or (run.stdout + run.stderr).strip()))
    return 0


if __name__ == "__main__":
    sys.exit(main())
