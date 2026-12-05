#!/usr/bin/env python3
"""Exercise the relocatable PC driver outside the TC directory."""
import os
from pathlib import Path
import shutil
import struct
import subprocess
import sys
import tempfile

tc = Path(sys.argv[1]).resolve()
ext = '.exe' if os.name == 'nt' else ''
with tempfile.TemporaryDirectory(prefix='tc driver ') as td:
    work = Path(td)
    source = work / 'hello.c'
    shutil.copyfile(tc / 'EXAMPLES' / 'HELLO.C', source)
    out = work / 'HELLO.EXE'
    subprocess.run([str(tc / 'BIN' / ('cc' + ext)), str(source), '-o', str(out)],
                   cwd=work, check=True)
    raw = out.read_bytes()
    off = struct.unpack_from('<I', raw, 60)[0]
    assert raw[off:off+6] == b'PE\0\0\xa8\x01'
    cpp = work / 'simple.cpp'
    cpp.write_text('int main() { return 7; }\n')
    obj = work / 'simple.obj'
    subprocess.run([str(tc / 'BIN' / ('sh4cxx' + ext)), str(cpp), '-o', str(obj)],
                   cwd=work, check=True)
    assert obj.read_bytes()[:7] == b'\x7fELF\x01\x02\x01'
    # Exercise the actual Java compiler and VM with the packaged class library.
    env = dict(os.environ, SH4JVM_LIB=str(tc / 'JAVA' / 'LIB'))
    java = work / 'Hello.java'
    java.write_text('public class Hello { public static void main(String[] args) { System.out.println("Hello from TC"); } }\n')
    subprocess.run([str(tc / 'BIN' / ('sh4jc' + ext)), '-d', str(work), str(java)],
                   cwd=work, env=env, check=True)
    assert (work / 'Hello.class').read_bytes()[:4] == b'\xca\xfe\xba\xbe'
    result = subprocess.run([str(tc / 'BIN' / ('java' + ext)), '-cp', str(work), 'Hello'],
                            cwd=work, env=env, check=True, capture_output=True, text=True)
    assert 'Hello from TC' in result.stdout, result.stdout
print('PASS: standalone C/C++ and Java toolchain smoke tests')
