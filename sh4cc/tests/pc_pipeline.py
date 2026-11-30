#!/usr/bin/env python3
"""Exercise the installed host compiler, linker and simulator on binary ELF I/O."""
import argparse
import os
from pathlib import Path
import subprocess
import tempfile

p = argparse.ArgumentParser()
p.add_argument('--bin-dir', type=Path, required=True)
p.add_argument('--source-dir', type=Path, required=True)
a = p.parse_args()
ext = '.exe' if os.name == 'nt' else ''
tools = {n: (a.bin_dir / (n + ext)).resolve() for n in ('sh4cc', 'shlink', 'sh4sim', 'asmsh_lite')}
def run(*args, **kw):
    return subprocess.run([str(x) for x in args], check=True, capture_output=True, **kw)
with tempfile.TemporaryDirectory(prefix='sh4cc pc ') as td:
    work = Path(td)
    # This ELF contains bytes subject to Windows text-mode translation.
    source = work / 'program.c'
    source.write_bytes(b'int v[3] = {26, 10, 6}; int main(void) { return v[0] + v[1] + v[2]; }\r\n')
    obj = work / 'program.obj'
    runtime = work / 'runtime.obj'
    image = work / 'program.bin'
    run(tools['sh4cc'], source, '-o', obj)
    assert obj.read_bytes().startswith(b'\x7fELF\x01\x02\x01')
    run(tools['sh4cc'], a.source_dir.resolve() / 'rt/simrt.c', '-o', runtime)
    run(tools['shlink'], '-f', 'bin', '-e', '_sim_start', '-o', image, runtime, obj)
    result = subprocess.run([str(tools['sh4sim']), str(image)], capture_output=True)
    assert result.returncode == 42, (result.returncode, result.stderr)
    asm = work / 'code.src'
    asm.write_text('.SECTION P,CODE\n.EXPORT _answer\n_answer:\n MOV #42,R0\n RTS\n NOP\n.END\n')
    asmobj = work / 'asm.obj'
    run(tools['asmsh_lite'], asm, '-object', asmobj)
    assert asmobj.read_bytes().startswith(b'\x7fELF\x01\x02\x01')
print('PASS: host compiler, linker, assembler and simulator')
