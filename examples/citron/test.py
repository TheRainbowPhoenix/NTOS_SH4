# (C) Phoebe, part of the SH-Compiler Toolchain. Please refer to the parent LICENSE for usage rights.

# Three delays, three ticks each
from pathlib import Path
import subprocess
import sys
import time

log = Path("build/serial.txt")
irq = Path("build/irq.txt")
log.write_bytes(b"")
irq.write_bytes(b"")
cmd = [sys.argv[1], "-M", "classpad", "-kernel", "build/citron.elf",
       "-display", "none", "-monitor", "none", "-serial", f"file:{log}",
       "-d", "int", "-D", str(irq)]
with subprocess.Popen(cmd) as guest:
    try:
        until = time.monotonic() + 5
        while guest.poll() is None and time.monotonic() < until:
            if log.read_bytes().count(b"\n") >= 3:
                break
            time.sleep(.01)
    finally:
        guest.terminate()
        try:
            guest.wait(timeout=2)
        except subprocess.TimeoutExpired:
            guest.kill()

data = log.read_bytes()
ticks = irq.read_bytes().count(b"exception 0x400 [interrupt]")
print(data, "TMU0 interrupts", ticks)
if data != b"cITRON\nABABABA\nPASS\n" or ticks < 9:
    sys.exit("Boot or task switching failed")
