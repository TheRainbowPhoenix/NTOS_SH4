# (C) Phoebe, part of the SH-Compiler Toolchain. Please refer to the parent LICENSE for usage rights.

import subprocess
import sys
import time
from pathlib import Path

for name, answer in [('hello', 'Hello, SH4'), ('inline', '3412'),
                     ('mix', 'dot = 20'), ('split', '3')]:
    image = Path('build', name + '.elf')
    log = image.with_suffix('.txt')
    log.write_bytes(b'')
    cmd = [sys.argv[1], '-M', 'classpad', '-kernel', str(image),
           '-display', 'none', '-monitor', 'none', '-serial', 'file:' + str(log)]
    with subprocess.Popen(cmd) as guest:
        try:
            end = time.monotonic() + 5
            while guest.poll() is None and time.monotonic() < end:
                if b'\n' in log.read_bytes():
                    break
                time.sleep(.01)
        finally:
            guest.terminate()
            try:
                guest.wait(timeout=2)
            except subprocess.TimeoutExpired:
                guest.kill()
    actual = log.read_bytes()
    print(name, actual)
    if actual != (answer + '\n').encode():
        sys.exit(name + ' failed')
