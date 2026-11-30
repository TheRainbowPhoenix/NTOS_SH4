#!/usr/bin/env python3
"""Build the fixed stress corpus with a big-endian no-FPU GCC cross compiler."""
import argparse
import hashlib
import json
from pathlib import Path
import subprocess

root = Path(__file__).resolve().parent
p = argparse.ArgumentParser()
p.add_argument('--gcc', required=True)
p.add_argument('--binutils-prefix-dir', default=None)
p.add_argument('--out', type=Path, required=True)
p.add_argument('--division-lib', type=Path, help='optional big-endian GCC runtime archive')
p.add_argument('--ld-emulation', default='shlelf_linux', help='GNU ld emulation (default: shlelf_linux)')
a = p.parse_args()
a.out.mkdir(parents=True, exist_ok=True)
levels = [('O0', ['-O0']), ('O1', ['-O1']), ('O2', ['-O2']),
          ('O3', ['-O3']), ('Os', ['-Os'])] + [(level+'-lto', ['-'+level, '-flto']) for level in ('O0','O1','O2','O3','Os')]
rows = []
for src in sorted((root / 'cases').glob('*.c')):
    for name, flags in levels:
        out = a.out / (src.stem + '_' + name + '.elf')
        if out.exists(): out.unlink()
        cmd = [a.gcc]
        if a.binutils_prefix_dir: cmd += ['-B', a.binutils_prefix_dir + '/']
        cmd += ['-mb', '-m4a-nofpu', '-ffreestanding', '-fno-builtin',
                '-fwrapv', '-fno-pie', '-no-pie', '-nostdlib', '-static']
        cmd += flags + [str(src)]
        if a.division_lib: cmd.append(str(a.division_lib))
        cmd += ['-Wl,-m,' + a.ld_emulation + ',-EB,-Ttext=0x8c010000,-e,main,-u,observed,--build-id=none', '-o', str(out)]
        try:
            proc = subprocess.run(cmd, capture_output=True, text=True, timeout=120)
            row = {'case': src.stem, 'level': name, 'source_sha256': hashlib.sha256(src.read_bytes()).hexdigest(),
                   'command': cmd, 'compile_exit': proc.returncode,
                   'diagnostics': (proc.stdout + proc.stderr).strip(),
                   'status': 'compiled' if proc.returncode == 0 and out.exists() else 'compile/link failed'}
        except subprocess.TimeoutExpired:
            row = {'case': src.stem, 'level': name, 'source_sha256': hashlib.sha256(src.read_bytes()).hexdigest(), 'status': 'compiler timeout', 'command': cmd}
        rows.append(row)
        print(src.stem, name, row['status'], flush=True)
        (a.out / 'gcc-build.json').write_text(json.dumps(rows, indent=2))
