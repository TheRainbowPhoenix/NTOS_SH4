#!/usr/bin/env python3
"""Run an .edl in RuK (ewxord branch), with the file writes the toolchain needs.

    RUK=../RuK python3 tools/ruk_edl.py [--root DIR] [--menu] program.edl [args...]

Files are read and written under --root (default: the payload's directory).
By default the program gets its arguments through the Toybox shell services;
--menu starts it like the Edelweiss menu does (arguments come from <name>.arg).
RuK itself only offers read-only native files, so create/delete/write are added here.
Prints the program's console output, then "exit=N steps=N" on stderr.
"""
import argparse
import io
import os
from pathlib import Path
import sys

sys.path.insert(0, os.environ.get('RUK', '../RuK'))
from run_edl import run                                    # noqa: E402
from ruk.exword import EXWord                              # noqa: E402
from ruk.jcore.edl import run_edl                          # noqa: E402
from ruk.jcore.edl_hle import EDLServices                  # noqa: E402


class WritableServices(EDLServices):
    def os_call(self, selector, a, b, c, d):
        try:
            if selector == 0x34:                            # create
                path = self.native_path(self.cstring(a))
                if path.exists():
                    return -1
                path.write_bytes(b'')
                return 0
            if selector == 0x35:                            # delete
                self.native_path(self.cstring(a)).unlink()
                return 0
            if selector == 0x37:                            # open
                path = self.native_path(self.cstring(a))
                handle = self.next_fd
                self.next_fd += 1
                data = bytearray(path.read_bytes())
                self.files[handle] = [data, 0, path if b != 1 else None]
                return handle
            if selector == 0x38:                            # close
                entry = self.files.pop(a, None)
                if entry is None:
                    return -1
                if entry[2]:
                    entry[2].write_bytes(entry[0])
                return 0
            if selector in (0x3a, 0x3b, 0x3c):              # size, seek, read
                entry = self.files.get(a)
                if entry is None:
                    return -1
                if selector == 0x3a:
                    return len(entry[0])
                if selector == 0x3b:
                    entry[1] = b
                    return 0
                chunk = bytes(entry[0][entry[1]:entry[1] + c])
                self.write(b, chunk)
                entry[1] += len(chunk)
                return len(chunk)
            if selector == 0x3d:                            # write
                entry = self.files.get(a)
                if entry is None or not entry[2]:
                    return -1
                data, offset = entry[0], entry[1]
                data[offset:offset + c] = self.read(b, c)
                entry[1] += c
                return c
        except (OSError, ValueError):
            return -1
        return super().os_call(selector, a, b, c, d)


def run_payload(edl, args=(), root=None, menu=False, max_steps=3_000_000_000, output=None):
    """returns (exit status, instructions executed)"""
    edl = Path(edl)
    machine = EXWord(debug=False)
    script, rest = (None, ()) if menu else ((args[0] if args else ''), args[1:])
    services = WritableServices(machine, root or edl.parent, edl, script, rest, output=output)
    if menu:                                                # the "press a key" at the end
        services.edl_events.append((5).to_bytes(4, 'big') + bytes(8))
    symbols = run_edl(machine, edl, services)
    result, steps, _ = run(machine, services, symbols, max_steps)
    return result, steps


def main():
    parser = argparse.ArgumentParser()
    parser.add_argument('--root', type=Path)
    parser.add_argument('--menu', action='store_true')
    parser.add_argument('edl', type=Path)
    parser.add_argument('args', nargs=argparse.REMAINDER)
    options = parser.parse_args()
    result, steps = run_payload(options.edl, options.args, options.root, options.menu)
    print(f'exit={result} steps={steps}', file=sys.stderr)
    return 0 if result == 0 else 1


if __name__ == '__main__':
    sys.exit(main())
