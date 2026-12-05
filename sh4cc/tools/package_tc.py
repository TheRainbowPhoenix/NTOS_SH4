#!/usr/bin/env python3
"""Stage complete standalone TC trees; never confuse PC and SH4 executables."""
import argparse
import os
from pathlib import Path
import shutil
import struct
import sys

NATIVE = ('SH4CC.EXE', 'SHLINK.EXE', 'ASMSH.EXE', 'TC.EXE', 'CC.EXE',
          'RC.EXE', 'TC32.EXE', 'PROGMAN.EXE', 'JB32.EXE', 'CONHOST.EXE',
          'SH4CPP.EXE', 'SH4JVM.EXE', 'SH4JCC.EXE', 'JAVA.EXE', 'SH4JC.EXE')
HOST = ('sh4cc', 'shlink', 'asmsh', 'asmsh_lite', 'sh4sim', 'sh4cpp',
        'sh4cxx', 'sh4jc', 'sh4jvm', 'java', 'rc', 'cc')


def need(condition, message):
    if not condition:
        raise ValueError(message)


def pe_machine(path):
    data = path.read_bytes()
    need(data[:2] == b'MZ' and len(data) >= 64, f'{path}: not a PE')
    off = struct.unpack_from('<I', data, 60)[0]
    need(data[off:off+4] == b'PE\0\0' and off+26 <= len(data), f'{path}: invalid PE')
    need(struct.unpack_from('<H', data, off+24)[0] == 0x10b, f'{path}: not PE32')
    return struct.unpack_from('<H', data, off+4)[0]


def validate_target(target):
    for name in NATIVE:
        need((target / 'BIN' / name).is_file(), f'missing native TC executable: {name}')
    for p in (target / 'BIN').iterdir():
        if p.suffix.upper() == '.EXE':
            need(pe_machine(p) == 0x1a8, f'{p}: expected SH4BE PE32')
    for name in ('java/lang/Iterable.class', 'java/io/File.class'):
        p = target / 'JAVA' / 'LIB' / name
        need(p.is_file() and p.read_bytes()[:4] == b'\xca\xfe\xba\xbe',
             f'{p}: missing or invalid Java class library')
    for name in ('NTRT.RSP', 'WINRT.RSP'):
        rsp = target / 'LIB' / name
        for line in rsp.read_text().splitlines():
            if line.startswith('-l '):
                leaf = line.rsplit('\\', 1)[-1]
                p = target / 'LIB' / leaf
                need(p.read_bytes()[:7] == b'\x7fELF\x01\x02\x01', f'{p}: expected SH4 ELF object')
    for name in ('stdio.h', 'conio.h', 'windows.h', 'graphics.h'):
        need((target / 'INCLUDE' / name).is_file(), f'missing {name}')
    need((target / 'EXAMPLES' / 'HELLO.C').is_file(), 'missing HELLO.C')


def host_machine(path, kind):
    if kind == 'windows':
        need(pe_machine(path) == 0x14c, f'{path}: expected i386 PE32')
    else:
        data = path.read_bytes()
        need(data[:7] == b'\x7fELF\x01\x01\x01' and
             struct.unpack_from('<H', data, 18)[0] == 3, f'{path}: expected i386 ELF32')


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('kind', choices=('native', 'linux', 'windows'))
    parser.add_argument('--target', type=Path, required=True)
    parser.add_argument('--host', type=Path)
    parser.add_argument('--out', type=Path, required=True)
    a = parser.parse_args()
    validate_target(a.target)
    if a.out.exists():
        shutil.rmtree(a.out)
    shutil.copytree(a.target, a.out)
    source = Path(__file__).resolve().parents[1]
    shutil.copyfile(source / 'LICENSE', a.out / 'LICENSE.txt')
    if a.kind == 'native':
        (a.out / 'README.txt').write_text(
            'Neptune NT SH4 big-endian toolchain\nCopy TC to the Neptune volume root.\n'
            'BIN contains native Neptune programs. Requires Neptune OS, not desktop Windows NT.\n'
            'LIB contains target runtime objects and response files. EXAMPLES contains target code.\n',
            encoding='utf-8')
        return
    need(a.host is not None, '--host required for PC package')
    # Preserve the entire device tool set, but keep SH4 programs out of the host BIN.
    (a.out / 'BIN').rename(a.out / 'TARGET-BIN')
    (a.out / 'BIN').mkdir()
    ext = '.exe' if a.kind == 'windows' else ''
    for name in HOST:
        filename = name + ext
        src = a.host / filename
        host_machine(src, a.kind)
        dest = a.out / 'BIN' / filename
        shutil.copy2(src, dest)
        if a.kind == 'linux':
            dest.chmod(0o755)
    # Keep target response files separately; PC response paths are relative to TC.
    for name in ('NTRT.RSP', 'WINRT.RSP'):
        path = a.out / 'LIB' / name
        raw = path.read_text()
        (a.out / 'LIB' / ('TARGET-' + name)).write_bytes(path.read_bytes())
        path.write_text(raw.replace('\\TC\\LIB\\', 'LIB/'), encoding='ascii')
    (a.out / 'README.txt').write_text(
        f'SH4CC standalone {a.kind} x86 (32-bit)\n'
        'BIN contains native host tools; generated programs target Neptune SH4BE, not the PC.\n'
        'TARGET-BIN contains the full native Neptune GUI/editor/driver tool set, not runnable on PC.\n'
        'LIB, INCLUDE and EXAMPLES are the Neptune target SDK. Example EXEs are SH4.\n'
        'Run from TC: BIN/cc EXAMPLES/HELLO.C -o HELLO.EXE (use BIN\\cc.exe on Windows).\n'
        'Or run BIN/sh4cc -I INCLUDE EXAMPLES/HELLO.C -o HELLO.OBJ and\n'
        'BIN/shlink @LIB/NTRT.RSP -o HELLO.EXE HELLO.OBJ from TC.\n'
        'CC accepts one source, -I, -D, -o; no -r (a PC cannot execute SH4 PE).\n'
        'For resource scripts use RC, compile generated C, then link the resource object too.\n'
        'SH4CXX emits an object via the experimental C++ front end; SH4JC compiles Java class files; JAVA/SH4JVM runs them.\n'
        'Set SH4JVM_LIB to the absolute path of TC/JAVA/LIB before using the PC Java tools.\n'
        'TARGET-NTRT.RSP and TARGET-WINRT.RSP retain the native Neptune paths.\n'
        'Linux binaries require 32-bit x86 glibc support. Windows executables are statically linked MinGW builds.\n',
        encoding='utf-8')
    print(f'PASS {a.kind}: {len(HOST)} native 32-bit tools and complete Neptune SDK')


if __name__ == '__main__':
    main()
