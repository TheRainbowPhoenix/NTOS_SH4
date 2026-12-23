"""check.py: C++ programs through sh4cpp and sh4cc must print what g++'s builds printed (*.txt),
decorated names and sizes must be those of Microsoft's compilers (names.txt, layout.txt, taken from clang -target
thumbv7-windows-msvc)"""
import os, re, subprocess, sys
here = os.path.dirname(os.path.abspath(__file__))
root = os.path.dirname(os.path.dirname(here))
os.chdir(root)
B = 'build/cpp'
os.makedirs(B, exist_ok=True)

def run(*c):
    r = subprocess.run(c, capture_output=True, text=True)
    if r.returncode:
        sys.exit('FAIL %s\n%s%s' % (' '.join(c), r.stdout[-300:], r.stderr[-600:]))
    return r.stdout

ABI = 'gcc'
def make(name, *inc):
    run('./sh4cc', '-P', '-D__cplusplus=1', *inc, '-Iinclude', name, '-o', B + '/x.ii')
    base = B + '/' + os.path.basename(name).split('.')[0]
    run('./sh4cpp', '-GX', '-GR', B + '/x.ii', '-o', base + '.c')
    run('./sh4cc', '-abi', ABI, base + '.c', '-o', base + '.o')
    return base + '.o'

def link(out, *objects):
    run('./sh4cpp', '-init', B + '/init.c', *objects)
    run('./sh4cc', B + '/init.c', '-o', B + '/init.o')
    run('./shlink', '-f', 'bin', '-e', '_sim_start', '-o', out, 'build/simrt.o', *objects, B + '/init.o', B + '/cxxrt.o',
        B + '/libc.o', B + '/print.o', 'build/softfp.o', 'build/rt64.o')
    return run('build/sh4sim', out)

for ABI in ('gcc', 'shc', 'ms'):
    for source, name in (('rt/cxxrt.c', 'cxxrt'), ('test/cpp/libc.c', 'libc'), ('test/print.c', 'print')):
        run('./sh4cc', '-abi', ABI, source, '-o', B + '/' + name + '.o')
    for name in 'classes bases except template args thunk members values'.split():
        if link(B + '/' + name + '.bin', make(here + '/' + name + '.cpp')) != open(here + '/' + name + '.txt').read():
            sys.exit('FAIL %s, -abi %s' % (name, ABI))
        print('PASS', name, ABI)
ABI = 'gcc'
text = open(make(here + '/names.cpp')[:-1] + 'c').read()
missing = [n for n in open(here + '/names.txt').read().split() if '`%s`' % n not in text]
if missing:
    sys.exit('FAIL names: ' + ' '.join(missing))
print('PASS names')
text = open(make(here + '/layout.cpp')[:-1] + 'c').read()
for line in open(here + '/layout.txt'):
    name, size = line.split()
    if int(re.search(r'\?size_%s@[^`]*`\[(\d+)\]' % name, text)[1]) != int(size):
        sys.exit('FAIL size of ' + name)
print('PASS layout')
