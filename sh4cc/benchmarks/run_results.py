#!/usr/bin/env python3
"""Compile with PC SH4CC and execute it and prebuilt GCC ELFs in RuK."""
import argparse
import hashlib
import json
from pathlib import Path
import re
import struct
import subprocess
import sys
from oracle import expected_words
BASE = 0x8c000000
LIMIT = 6000000
root = Path(__file__).resolve().parent
p = argparse.ArgumentParser()
p.add_argument('--ruk', type=Path, required=True)
p.add_argument('--bin-dir', type=Path, required=True)
p.add_argument('--gcc-results', type=Path, required=True)
p.add_argument('--out', type=Path, required=True)
a = p.parse_args()
sys.path.insert(0, str(a.ruk.resolve()))
from ruk.jcore.cpu import CPU
from ruk.jcore.memory import Memory, MemoryMap

def elf(path):
    data = path.read_bytes()
    if data[:6] != b'\x7fELF\x01\x02': raise ValueError('not ELF32 big endian')
    shoff = struct.unpack_from('>I', data, 32)[0]
    entsize, count = struct.unpack_from('>HH', data, 46)
    sections = [struct.unpack_from('>10I', data, shoff + i*entsize) for i in range(count)]
    symbols = {}
    for sec in sections:
        if sec[1] != 2: continue
        strings = sections[sec[6]]
        for off in range(sec[4], sec[4] + sec[5], sec[9]):
            name, value, size, info, other, index = struct.unpack_from('>IIIBBH', data, off)
            pos = strings[4] + name
            name = data[pos:data.find(b'\0', pos)].decode('ascii', errors='replace')
            if name: symbols[name] = value
    return data, sections, symbols

def execute(memory, entry, observed, name):
    mm = MemoryMap(); mm.add(BASE, memory)
    cpu = CPU(mm, entry); cpu.regs[15] = BASE + 0xf00000; cpu.regs['pr'] = BASE + 0xe00000
    count = 0
    while cpu.pc != BASE + 0xe00000 and count < LIMIT:
        cpu.step(); count += 1
        if cpu.ebreak: raise RuntimeError('RUK stopped at %08x' % cpu.pc)
    if cpu.pc != BASE + 0xe00000: raise RuntimeError('instruction limit at %08x' % cpu.pc)
    expected = expected_words(name)
    actual = [memory.read32(observed - BASE + 4*i) for i in range(len(expected))]
    return {'status': 'pass' if cpu.regs[0] == 0 and actual == expected else 'wrong result',
            'return': cpu.regs[0], 'steps': count, 'observed': actual, 'expected': expected}

def call(cmd):
    try:
        p = subprocess.run([str(x) for x in cmd], capture_output=True, text=True, timeout=60)
        return p.returncode, p.stdout, p.stderr
    except subprocess.TimeoutExpired: return None, '', 'timeout'

def pc_case(src):
    exe = '.exe' if sys.platform == 'win32' else ''
    compiler = a.bin_dir / ('sh4cc' + exe); linker = a.bin_dir / ('shlink' + exe)
    obj = a.out / (src.stem + '_sh4cc.obj'); image = a.out / (src.stem + '_sh4cc.bin')
    for path in (obj, image):
        if path.exists(): path.unlink()
    rc, so, se = call([compiler, src, '-o', obj, '-map'])
    row = {'case': src.stem, 'compiler': 'sh4cc-pc', 'compile_exit': rc,
           'source_sha256': hashlib.sha256(src.read_bytes()).hexdigest(), 'diagnostics': so + se}
    if rc != 0 or not obj.exists(): row['status'] = 'compile failed'; return row
    data, sections, _ = elf(obj)
    row['code_bytes'] = sum(s[5] for s in sections if s[2] & 4)
    rc, so, se = call([linker, '-f', 'bin', '-e', '_main', '-map', '-o', image, obj])
    row.update(link_exit=rc, link_diagnostics=so+se)
    if rc != 0 or not image.exists(): row['status'] = 'link failed'; return row
    symbols = {m.group(2): int(m.group(1),16) for m in re.finditer(r'^([0-9a-fA-F]+)\s+(\S+)', so, re.M)}
    mem = Memory(16<<20); mem.write_bin(0, image.read_bytes())
    try: row.update(execute(mem, symbols['_main'], symbols['_observed'], src.stem))
    except Exception as e: row.update(status='execution error', error=str(e))
    return row

def gcc_case(row):
    if row['status'] != 'compiled': return row
    path = a.gcc_results / (row['case'] + '_' + row['level'] + '.elf')
    try:
        data, sections, symbols = elf(path)
        row['code_bytes'] = sum(s[5] for s in sections if s[2]&4)
        mem = Memory(16<<20)
        for sec in sections:
            if sec[2]&2 and sec[1] != 8 and sec[5]:
                address = sec[3] - BASE
                if address < 0 or address + sec[5] > (16<<20): raise ValueError('section outside RAM')
                mem.write_bin(address, data[sec[4]:sec[4]+sec[5]])
        row.update(execute(mem, symbols['main'], symbols['observed'], row['case']))
    except Exception as e: row.update(status='execution error', error=str(e))
    return row

a.out.mkdir(parents=True, exist_ok=True)
results=[]
for src in sorted((root / 'cases').glob('*.c')):
    r=pc_case(src);results.append(r);print('sh4cc',src.stem,r['status'],r.get('code_bytes'),r.get('steps'),flush=True)
    (a.out / 'pc-results.json').write_text(json.dumps(results,indent=2))
gccrows=json.loads((a.gcc_results/'gcc-build.json').read_text())
for row in gccrows:
    src=root/'cases'/(row['case']+'.c')
    if hashlib.sha256(src.read_bytes()).hexdigest()!=row.get('source_sha256'): raise ValueError('source changed: '+str(src))
    r=gcc_case(row);print('gcc',r['case'],r['level'],r['status'],r.get('code_bytes'),r.get('steps'),flush=True)
    (a.out/'gcc-results.json').write_text(json.dumps(gccrows,indent=2))
