"""abi.py [first [count]]: calls across conventions. Random functions, one half compiled by sh4cc and the other by
sh4-linux-gnu-gcc when there is one, else both by sh4cc. Every value that arrives is compared by the callee and by
the caller. GCC speaks most of SHC's convention with -mrenesas. Left out: long long, which it passes in registers, and
structures as results, for which it skips r4, and structures below four bytes, which it puts at the other end
of their word. The listings of SHC 9.4 show neither."""
import os, random, shutil, subprocess, sys, tempfile
root = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
first, count = int((sys.argv + ['1'])[1]), int((sys.argv + ['1', '40'])[2]) if len(sys.argv) > 2 else 40
gcc = shutil.which('sh4-linux-gnu-gcc')
D = tempfile.mkdtemp()

def run(*c):
    r = subprocess.run(c, capture_output=True, text=True, cwd=root, errors='replace')
    if r.returncode:
        sys.exit('FAIL %s\n%s%s' % (' '.join(c), r.stdout[-400:], r.stderr[-800:]))
    return r.stdout

STRUCTS = ['char a;', 'char a, b;', 'char a, b, c;', 'char a, b, c, d;', 'short a;', 'short a, b;', 'short a, b, c;', 'int a;',
           'int a; char b;', 'int a, b;', 'char a; short b; char c;', 'int a, b, c;', 'int a, b, c, d, e;', 'char a, b, c, d, e;',
           'short a; int b;', 'int a, b; short c;']
def members(k):
    out, t = [], ''
    for part in STRUCTS[k].split(';')[:-1]:
        out += [x.strip().split()[-1] for x in part.split(',')]
    return out

def program(rng, shc, name):
    """text for the callee's module and for the caller's"""
    head = ''.join('struct S%d { %s };\n' % (i, s) for i, s in enumerate(STRUCTS)) + 'extern int bad;\nint *hold(int *);\n'
    callee, caller, calls = '', '', ''
    for f in range(12):
        simple = ['char', 'short', 'int', 'unsigned', 'int', 'float'] + ([] if shc else ['long long'])
        fit = [i for i in range(len(STRUCTS)) if not (shc and i in (0, 1, 2, 4))]
        pick = lambda: rng.choice(simple) if rng.random() < .6 else 'struct S%d' % rng.choice(fit)
        types = [pick() for _ in range(rng.randrange(0, 9))]
        extra = [rng.choice(['int', 'struct S7', 'struct S9', 'struct S11'] + ([] if shc else ['long long'])) for _ in range(rng.randrange(1, 5))] if types and rng.random() < .3 else []
        if extra and types[-1] in ('char', 'short', 'float'):
            types[-1] = 'int'
        result = rng.choice(['int', 'char', 'float', 'short']) if shc else pick()
        def val(t):
            if t == 'long long': return '0x%xLL' % rng.randrange(1 << 62)
            if t == 'float': return '%d.0f' % rng.randrange(-900, 900)
            if t == 'char': return str(rng.randrange(-128, 128))
            if t == 'short': return str(rng.randrange(-32768, 32768))
            return str(rng.randrange(-2**31 + 1, 2**31))
        def setup(t, v, ind=''):
            if t[0] != 's' or t == 'short': return '%s%s = %s;' % (ind, v, val(t))
            return ' '.join('%s%s.%s = %d;' % (ind, v, m, rng.randrange(-100, 100)) for m in members(int(t[8:])))
        sets = {i: setup(t, 'a%d' % i) for i, t in enumerate(types + extra)}
        rs = setup(result, 'r')
        def check(s): return ''.join('\tif (%s != %s) bad++;\n' % tuple(x.strip() for x in p.split('=')) for p in s.split(';')[:-1])
        plist = ', '.join('%s a%d' % (t, i) for i, t in enumerate(types)) or 'void'
        proto = '%s f%s%d(%s%s)' % (result, name, f, plist, ', ...' if extra else '')
        callee += proto + '\n{\n\t%s r;\n' % result
        n = len(types)
        if extra: callee += '\tVA p;\n' + ''.join('\t%s a%d;\n' % (t, n + i) for i, t in enumerate(extra)) + '\tVSTART(p, a%d);\n' % (n - 1) + \
            ''.join('\ta%d = VARG(p, %s);\n' % (n + i, t) for i, t in enumerate(extra))
        callee += ''.join(check(sets[i]) for i in sets) + '\t%s\n\treturn r;\n}\n' % rs
        head += proto + ';\n'
        body = ''.join('\t%s a%d;\n' % (t, i) for i, t in enumerate(types + extra)) + '\t%s r;\n\tint k = %d;\n' % (result, f)
        if rng.random() < .4 :
            body += '\t%s (*q)(%s%s) = f%s%d;\n' % (result, plist, ', ...' if extra else '', name, f); fn = '(*q)'
        else: fn = 'f%s%d' % (name, f)
        body += ''.join('\t%s\n' % sets[i] for i in sets) + '\thold(&k);\n\tr = %s(%s);\n' % (fn, ', '.join('a%d' % i for i in range(n + len(extra))))
        body += check(rs) + '\tif (k != %d) bad++;\n' % f
        caller += 'void c%s%d(void)\n{\n%s}\n' % (name, f, body); calls += '\tc%s%d();\n' % (name, f)
    return head, callee, caller + 'void all%s(void)\n{\n%s}\n' % (name, calls)

VA = '#ifdef __SH4CC__\ntypedef char *VA;\n#define VSTART(p, l) ((p) = __va_next)\n#define VARG(p, t) (*(t *)(((p) += (sizeof(t) + 3) & ~3) - ((sizeof(t) + 3) & ~3)))\n' \
     '#else\n#define VA __builtin_va_list\n#define VSTART __builtin_va_start\n#define VARG __builtin_va_arg\n#endif\n'
run('./sh4cc', 'test/simrt.c', '-o', D + '/simrt.o'); run('./sh4cc', 'test/print.c', '-o', D + '/print.o')
run('./sh4cc', 'rt/softfp.c', '-o', D + '/softfp.o'); run('./sh4cc', 'rt/int64.c', '-o', D + '/int64.o')
GF = [gcc, '-mb', '-m4-nofpu', '-O2', '-w', '-fsigned-char', '-ffreestanding', '-fno-builtin', '-fno-pic', '-fno-stack-protector', '-fleading-underscore', '-mno-fdpic']
done = 0
if gcc:
    open(D + '/glue.c', 'w').write('void *memcpy(void *d, const void *s, unsigned n) { char *a = d; const char *b = s; while (n--) *a++ = *b++; return d; }\n'
        'void *memset(void *d, int c, unsigned n) { char *a = d; while (n--) *a++ = c; return d; }\n'
        'typedef union { float f; unsigned u; } U;\nint __nesf2(float a, float b) { U x, y; x.f = a; y.f = b; return x.u != y.u && ((x.u | y.u) << 1); }\n'
        'int __eqsf2(float a, float b) { return __nesf2(a, b); }\n')
    run(*[x for x in GF], '-fno-tree-loop-distribute-patterns', '-c', D + '/glue.c', '-o', D + '/glue.o')
for seed in range(first, first + count):
    for abi in ('gcc', 'shc', 'ms'):
        rng = random.Random('%s %d' % (abi, seed))
        g = gcc and abi != 'ms' and not (abi == 'shc' and seed % 4 == 0)
        objects = []
        for name in 'AB':
            head, callee, caller = program(rng, bool(g and abi == 'shc'), name)
            for part, text in ((0, callee), (1, caller)):
                base = '%s/%s%d' % (D, name, part)
                open(base + '.c', 'w').write(VA + head + text)
                if g and part == (name == 'A'):
                    run(*GF, *(['-mrenesas'] if abi == 'shc' else []), '-c', base + '.c', '-o', base + '.o')
                else:
                    run('./sh4cc', '-abi', abi, base + '.c', '-o', base + '.o')
                objects.append(base + '.o')
        open(D + '/main.c', 'w').write('int bad; int *hold(int *p) { return p; } int printf(char *, ...); void allA(void); void allB(void);\n'
                                       'int main(void) { allA(); allB(); printf("%d\\n", bad); return 0; }\n')
        run('./sh4cc', D + '/main.c', '-o', D + '/main.o')
        run('./shlink', '-f', 'bin', '-e', '_sim_start', '-o', D + '/t.bin', D + '/simrt.o', D + '/main.o', *objects, D + '/print.o', D + '/softfp.o',
            D + '/int64.o', *([D + '/glue.o'] if gcc else []))
        r = subprocess.run([root + '/build/sh4sim', D + '/t.bin'], capture_output=True, text=True, errors='replace')
        if r.stdout.strip() != '0':
            print('FAIL abi %s seed %d: %s%s (files in %s)' % (abi, seed, r.stdout[:200], r.stderr[:200], D)); sys.exit(1)
        done += 1
print('PASS abi: %d programs, %s' % (done, 'with ' + os.path.basename(gcc) if gcc else 'sh4cc only'))
shutil.rmtree(D)
