#!/usr/bin/env python3
"""Verify UPDADN2 uses the no-toolchain image and still rejects bad binaries."""
import sys
import tempfile
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / 'tools'))
from mkimage import main as mkimage
from package_dist import check_updadn2

HEADER = b'CASIO CY10x ADDIN MODULE FOR RELEASE ROM\0'


def reject(build, message):
    try:
        check_updadn2(build)
    except ValueError as exc:
        assert message in str(exc), str(exc)
    else:
        raise AssertionError(f'accepted invalid UPDADN2: {message}')


with tempfile.TemporaryDirectory() as tmp:
    build = Path(tmp)
    (build / 'notc').mkdir()
    fixture = build / 'payload'
    fixture.write_bytes(b'example PE contents')
    pairs = [f'\\Windows\\System32\\{name}={fixture}'
             for name in ('ntoskrnl.exe', 'ntdll.dll', 'smss.exe', 'cmd.exe')]
    lean = build / 'notc' / 'NEPTUNE.IMG'
    full = build / 'NEPTUNE.IMG'
    mkimage([str(lean), *pairs])
    mkimage([str(full), *pairs, f'\\TC\\CC.EXE={fixture}'])
    binary = build / 'UPDADN2.BIN'
    prefix = HEADER.ljust(128, b'\0') + b'loader'
    binary.write_bytes(prefix + lean.read_bytes())
    assert check_updadn2(build) == lean
    binary.write_bytes(prefix + full.read_bytes())
    reject(build, 'embedded image does not match')
    binary.write_bytes(b'bad header' + lean.read_bytes())
    reject(build, 'invalid CASIO header')
    binary.write_bytes(prefix + lean.read_bytes()[:-1])
    reject(build, 'embedded image does not match')
    lean.write_bytes(full.read_bytes())
    binary.write_bytes(prefix + full.read_bytes())
    reject(build, 'must not contain the C toolchain')
    lean.unlink()
    reject(build, 'missing UPDADN2 image')
print('PASS: UPDADN2 no-toolchain image selection and strict validation')
