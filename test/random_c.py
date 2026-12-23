# (C) Phoebe, part of the SH-Compiler Toolchain. Please refer to the parent LICENSE for usage rights.

"""Random C programs: SH4 output on the simulator must equal the PC compiler's.

python3 test/random_c.py [first seed] [count] [cc]

A program that fails stays in build/random. All arithmetic is defined for
the PC build (-fwrapv, shifts below 32, no division by 0).
"""

from concurrent.futures import ThreadPoolExecutor
from pathlib import Path
import random
import subprocess
import sys

DIR = Path("build/random")
CC = sys.argv[3] if len(sys.argv) > 3 else "gcc"


def plain(seed):
    R = random.Random(seed); o = []
    big = R.random() < .3
    names_i = ['g0','g1','g2','ug','gc','guc','gs','gus']
    def const():
        return R.choice([R.randint(-5,20), R.randint(-5,20), R.randint(-130,130), R.choice([127,128,129,-128,-129,255,256,254,-256,508,512,1000,4096,32767,32768,65535,65536,0x7fffffff,-0x7fffffff,0x10000000,-65536,12345678]), R.randint(-2**31+1,2**31-1)])
    def cs():
        v = const(); s = str(v) if v >= 0 else '(%d)' % v
        return s + ('u' if v >= 0 and R.random() < .15 else '')
    class F: pass
    def lv(f, d=1):  # assignable, pure
        k = R.random()
        if k < .5 and f.v: return R.choice(f.v)
        if k < .65: return R.choice(names_i)
        if k < .75: return 'ga[%s & 15]' % ex(f, d-1)
        if k < .8: return 'gb[%s & 31]' % ex(f, d-1)
        if k < .84: return 'gh[%s & 15]' % ex(f, d-1)
        if k < .92: return R.choice(['st.','sp->','sa[%s & 3].' % ex(f,d-1)]) + R.choice(['a','b','c','d','h','e[%s & 15]' % ex(f,d-1), 'z', 'y'])
        if f.arr: return 'la[%s & 7]' % ex(f, d-1)
        return 'ga[%d]' % R.randint(0,15)
    def ex(f, d):
        k = R.random()
        if d <= 0 or k < .12: return R.choice([cs(), cs(), R.choice(f.v) if f.v else '3', R.choice(names_i)]) if R.random()<.8 or d<-1 else lv(f, 0)
        if k < .25: return lv(f, d)
        a = lambda: ex(f, d-1)
        if k < .6: return '(%s %s %s)' % (a(), R.choice(['+','-','*','&','|','^','+','-']), a())
        if k < .66: return '(%s %s (%s & 31))' % (a(), R.choice(['<<','>>']), a())
        if k < .71: return '(%s %s %d)' % (a(), R.choice(['<<','>>']), R.randint(0,31))
        if k < .74: return '(%s %s %s)' % (a(), R.choice('/%'), R.choice(['((%s & 15) + 1)' % a(), str(R.choice([1,2,3,4,5,6,7,8,9,10,12,16,25,60,64,100,125,255,641,1000,1024,65537,1000003,0x7fffffff])) + R.choice(['','','u'])]))
        if k < .83: return '(%s %s %s)' % (a(), R.choice(['<','>','<=','>=','==','!=']), a())
        if k < .87: return '(%s %s %s)' % (a(), R.choice(['&&','||']), a())
        if k < .91: return '(%s ? %s : %s)' % (a(), a(), a())
        if k < .95: return R.choice(['-','~','!']) + '(' + a() + ')'
        return '(%s)%s' % (R.choice(['char','unsigned char','short','unsigned short','int','unsigned']), '(' + a() + ')')
    def st(f, d, ind):
        p = '\t' * ind; k = R.random(); out = []
        if f.budget <= 0: return [p + '%s = %s;' % (lv(f), ex(f, 1))]
        f.budget -= 1
        if k < .34: return [p + '%s = %s;' % (lv(f), ex(f, R.randint(1,3)))]
        if k < .44: return [p + '%s %s %s;' % (lv(f), R.choice(['+=','-=','^=','|=','&=','*=']), ex(f, 2))]
        if k < .48: return [p + '%s%s;' % (lv(f), R.choice(['++','--']))]
        if k < .50: return [p + '%s %s= %d;' % (lv(f), R.choice(['<<','>>']), R.randint(0,31))]
        if k < .52: return [p + '%s %s= %d;' % (lv(f), R.choice('/%'), R.choice([2,3,7,8,10,16,100,641]))]
        if k < .60 and f.idx:
            t = R.choice(f.v) if f.v else 'g0'
            c = '%s = %s(%s);' % (t, *(lambda q: (q[0], ', '.join(ex(f, 2) for _ in range(q[1]))))(R.choice(f.idx)))
            return [p + c]
        if d <= 0: return [p + '%s = %s;' % (lv(f), ex(f, 2))]
        blk = lambda: sum((st(f, d-1, ind+1) for _ in range(R.randint(1, 4))), [])
        if k < .73:
            out = [p + 'if (%s) {' % ex(f, 2)] + blk() + [p + '}']
            if R.random() < .4: out[-1] += ' else {'; out += blk() + [p + '}']
            return out
        if k < .82 and f.depth < 3:
            i = 'i%d' % f.depth; f.depth += 1
            n = R.randint(1, 9)
            h = R.choice(['for (%s = 0; %s < %d; %s++) {' % (i,i,n,i), 'for (%s = %d; %s; %s--) {' % (i,n,i,i), 'for (%s = %d; %s >= 0; %s -= 2) {' % (i,n,i,i)])
            body = blk()
            if R.random() < .2: body.insert(R.randint(0,len(body)), p + '\tif (%s) %s;' % (ex(f,1), R.choice(['break','continue'])))
            body.append(p + '\tga[%s & 15] %s %s;' % (i, R.choice(['=','+=']), ex(f, 1)))
            f.depth -= 1
            return [p + h] + body + [p + '}']
        if k < .88:
            dense = R.random() < .7; n = R.randint(2, 12)
            vals = list(range(R.choice([0,0,-3,100,40000]), 1000000))[:n] if dense else R.sample([-1000,-1,0,1,5,77,127,128,300,70000,99999,-40000], min(n,10))
            v0 = vals[0]
            out = [p + 'switch (%s) {' % (('(%s & 15) + %d' % (ex(f,1), v0)) if dense else ex(f,1))]
            for v in vals:
                out.append(p + 'case %d:' % v)
                if R.random() < .85: out += st(f, d-1, ind+1)
                if R.random() < .75: out.append(p + '\tbreak;')
            if R.random() < .6: out += [p + 'default:'] + st(f, d-1, ind+1)
            return out + [p + '}']
        if k < .91: return [p + 'if (%s) return %s;' % (ex(f,2), ex(f,1))]
        if k < .95:
            q = R.choice(['p = ga;\n%s\tfor (j = 0; j < 8; j++) *p++ = %s;' % (p, ex(f,1).replace('ga[','gz[')),
                 'q = gb;\n%s\tr = gd;\n%s\twhile ((*r++ = *q++) && r < gd + 30);' % (p,p),
                 'p = ga + 3;\n%s\tj = 0;\n%s\tdo { j += *p; p++; } while (p < ga + 9);\n%s\tg1 ^= j;' % (p,p,p),
                 'q = gb;\n%s\tfor (j = 0; j < 20; j++) g2 += *q++ * j;' % p,
                 'g1 += (&sa[%s & 3] - sa) + (&ga[%s & 15] - ga);' % (ex(f,1), ex(f,1)),
                 'h = gh;\n%s\tfor (j = 0; j < 7; j++) { *h = *h + j; h++; g2 ^= *h; }' % p])
            return [p + '{', p + '\t' + q, p + '}']
        if k < .97: return [p + R.choice(['sa[%s & 3] = st;','st = sa[%s & 3];','*sp = sa[%s & 3];','sp = &sa[%s & 3];','tt = tu; tu.x = %s;','sa[2].t = tt; tt.w = %s;']) % ex(f,1)]
        return [p + '{ struct T w; w.x = %s; w.w = 5; w.v = 3; tu = ft(w, %s); }' % (ex(f,1), ex(f,1))]
    o += ['int write(int f, char *b, int n);',
     'struct T { int x; short w; char v; };',
     'struct S { char a; int b; short c; unsigned char d; unsigned short h; int e[16]; int z; struct T t; char y; };',
     'int g0 = 5, g1 = -7, g2; unsigned ug = 3000000000u; char gc = -3; unsigned char guc = 200; short gs = -300; unsigned short gus = 60000;',
     'int ga[16] = {1,-2,3,-4,5,-6,7,-8,900,-1000,11111,-12222,130000,-140000,1500000,-16}; int gz[16] = {7,6,5};',
     'char gb[32] = "The quick brown fox jumps over"; char gd[32]; short gh[16] = {1,-2,300,-4000};',
     'struct S st, sa[4], *sp; struct T tt, tu;',
     'void put(int v) { char t[9]; int k, d; for (k = 0; k < 8; k++) { d = (v >> (28 - 4 * k)) & 15; t[k] = d < 10 ? \'0\' + d : \'a\' + d - 10; } t[8] = \'\\n\'; write(1, t, 9); }',
     'int hash; void mix(int v) { hash = (hash << 5) + (hash >> 27) + v; hash ^= hash >> 11 & 0xfffff; }',
     'struct T ft(struct T a, int k) { a.x += k; a.w ^= k; a.v = k; return a; }',
     'void dump(void) { int i, j; for (i = 0; i < 16; i++) { mix(ga[i]); mix(gh[i]); mix(gz[i]); } for (i = 0; i < 32; i++) { mix(gb[i]); mix(gd[i]); } put(hash);',
     ' for (j = 0; j < 5; j++) { struct S *s = j < 4 ? &sa[j] : &st; mix(s->a); mix(s->b); mix(s->c); mix(s->d); mix(s->h); mix(s->z); mix(s->y); mix(s->t.x); mix(s->t.w); mix(s->t.v); for (i = 0; i < 16; i++) mix(s->e[i]); } put(hash);',
     ' put(g0); put(g1); put(g2); put(ug); put(gc); put(guc); put(gs); put(gus); put(tt.x); put(tt.w); put(tu.x); put(tu.w); put(tu.v); }']
    fs = []
    for n in range(R.randint(2, 5)):
        f = F(); f.idx = fs[:]; f.depth = 0; f.budget = R.choice([8, 20, 40, 90 if big else 30])
        np = R.randint(0, 7); types = ['int','int','unsigned','char','unsigned char','short','unsigned short']
        ps = ['%s %sp%d' % (R.choice(types), R.choice(['','','register ']) and '', i) for i in range(np)]
        nl = R.randint(1, 14 if big else 6)
        f.v = ['p%d' % i for i in range(np)] + ['l%d' % i for i in range(nl)]; f.arr = R.random() < .5
        o.append('%s f%d(%s)\n{' % (R.choice(['int','int','unsigned','char','short','unsigned char']), n, ', '.join(ps) or 'void'))
        o.append('\tint i0 = 0, i1 = 0, i2 = 0, j; int *p; char *q, *r; short *h;')
        for i in range(nl): o.append('\t%s l%d = %s;' % (R.choice(types), i, cs()))
        if f.arr: o.append('\tint la[8] = {1,2,3,4,5,6,7,8};')
        body = sum((st(f, 3, 1) for _ in range(R.randint(2, 12 if big else 7))), [])
        o += body + ['\treturn %s;\n}' % ex(f, 2)]
        fs.append(('f%d' % n, np))
    o.append('int main(void)\n{\n\tint k;\n\tsp = &sa[1];\n\tfor (k = 0; k < 3; k++) {')
    f = F(); f.v = ['k']; f.arr = 0; f.idx = fs; f.depth = 0; f.budget = 0
    for n, np in fs: o.append('\t\tput(%s(%s)); dump();' % (n, ', '.join(ex(f, 1) for _ in range(np))))
    o.append('\t}\n\treturn 0;\n}')
    return '\n'.join(o) + '\n'


def varied(seed):
    R = random.Random(seed*7+1)
    base = plain(seed)
    # splice more kinds of code into the first generator's program
    pre = '''
#ifdef __SH4CC__
typedef char *va_list;
#define va_start(ap, last) ((ap) = __va_next)
#define va_arg(ap, type) (*(type *)(((ap) += 4) - 4))
#define va_end(ap) ((void)0)
#else
#include <stdarg.h>
#endif
int m2[4][8]; unsigned char mb[3][5]; volatile int vg; int late1; static int late2; char *late3; float fg; unsigned uz;
struct N { struct S s[2]; struct T t[3]; char tag[5]; short q; }; struct N nn, *np = &nn;
union U { int i; short h[2]; unsigned char b[4]; } uu;
int apply(int (*f)(int, int), int a, int b) { return f(a, b); }
int add2(int a, int b) { return a + b; } int sub2(int a, int b) { return a - b; } int mix2(int a, int b) { return (a << 3 ^ b) + (a >> 5); }
int (*ops[3])(int, int) = { add2, sub2, mix2 };
int vsum(int n, ...) { va_list ap; int t = 0; va_start(ap, n); while (n-- > 0) t = t * 3 + va_arg(ap, int); va_end(ap); return t; }
int vsum4(int a, int b, int c, int d, ...) { va_list ap; int t = a + b * c; va_start(ap, d); while (d-- > 0) t ^= va_arg(ap, int) + d; va_end(ap); return t; }
int fib(int n) { return n < 2 ? n : fib(n - 1) + fib(n - 2); }
int gcd(int a, int b) { if (!b) return a; return gcd(b, a % b); }
int classify(int c) { if (c >= 'a' && c <= 'z') return 1; if (c >= 'A' && c <= 'Z') return 2; if (c >= '0' && c <= '9') return 3; if (c == '_' || c == '$') return 4; return 0; }
int len(char *s) { char *p = s; while (*p) p++; return p - s; }
char *copy(char *d, char *s) { char *r = d; while ((*d++ = *s++)) ; return r; }
int cmp(char *a, char *b) { while (*a && *a == *b) { a++; b++; } return *a - *b; }
void rev(char *s, int n) { char *e = s + n - 1, t; while (s < e) { t = *s; *s++ = *e; *e-- = t; } }
int bits(unsigned x) { int n = 0; while (x) { n += x & 1; x >>= 1; } return n; }
int find(int *a, int n, int v) { int i; for (i = 0; i < n; i++) if (a[i] == v) return i; return -1; }
int neighbours(int *a, int i) { return a[i - 1] * 2 + a[i] - a[i + 1] + a[i + 2]; }
int far_off(struct N *p, int i) { p->t[1].x += i; p->t[2].w = i; p->q = p->t[1].x; p->tag[3] = i; p->s[1].z = p->q + p->tag[3]; return p->s[1].z + p->t[2].w; }
int big_frame(int k) { int a[70], b[70]; char c[90]; int i, t = 0; for (i = 0; i < 70; i++) { a[i] = i * k; b[i] = a[i] ^ i; c[i] = b[i]; } c[80] = k; a[69] = c[80]; for (i = 0; i < 70; i += 3) t += a[i] - b[69 - i] + c[i]; return t + a[69] + vsum(6, a[1], b[2], c[3], a[4], b[5], k); }
int many(int a, int b, int c, int d, int e, char f, short g, unsigned char h, int i, int j) { return a - b * 2 + c * 3 - d * 4 + e * 5 - f * 6 + g * 7 - h * 8 + i * 9 - j; }
'''
    st = []
    v = lambda: R.choice(['g0','g1','g2','k','(int)ug','gc','guc','gs','gus','ga[3]','ga[k & 15]','m2[k & 3][2]', str(R.randint(-300,300)), 'vg', 'uu.i'])
    for _ in range(R.randint(4, 14)):
        a, b, c = v(), v(), v()
        st.append(R.choice([
          'g0 = ops[(%s & 0x7fffffff) %% 3](%s, %s);' % (a,b,c), 'g1 = apply(%s, %s, %s);' % (R.choice(['add2','sub2','mix2']),a,b),
          'g2 = vsum(5, %s, %s, %s, 7, k);' % (a,b,c), 'g2 ^= vsum4(%s, 3, %s, 3, 1, %s, 5);' % (a,b,c), 'g0 += fib(k + %d);' % R.randint(1,9),
          'g1 = gcd(%s & 1023, %d);' % (a, R.randint(1,99)), 'g2 += classify(%s & 127);' % a, 'gb[31] = gd[31] = 0; g0 = len(gb) + cmp(gb, gd);', 'copy(gd, "%s"); rev(gd, len(gd));' % ('abcdefghij'*3)[:R.randint(0,28)],
          'g1 ^= bits(%s);' % a, 'g2 = find(ga, 16, %s);' % a, 'g0 = neighbours(ga, (%s & 7) + 1);' % a, 'g1 += far_off(np, %s);' % a, 'g2 -= big_frame(%s);' % a,
          'g0 ^= many(%s, %s, %s, 4, 5, %s, 7, 200, 9, 10);' % (a,b,c,a), 'm2[%s & 3][%s & 7] += %s; mb[2][%s & 3] = %s; g1 += mb[2][1] + m2[1][%s & 7];' % (a,b,c,a,b,c),
          'vg = %s; vg++; g2 += vg * vg;' % a, 'uu.i = %s; g1 += uu.h[0] - uu.h[1]; g0 += uu.b[%s & 1] ^ uu.b[3];' % ('0x5a5a0000 + 0x5a5a' , b),
          'fg = (float)(%s & 4095) * 0.75f - 3.5f; if (fg > 100.0f) fg = fg / 3.0f; g2 += (int)fg; g1 += fg < 2.0f;' % a,
          '{ float x = %d.0f, y = (float)(%s & 255); x += y; x *= x; g0 ^= (int)(x - y); }' % (R.randint(-9,9), a),
          '{ static int calls = 3; calls += %s & 7; g0 += calls; }' % a, '{ int n = %s & 7; again%d: g1 += n; if (n-- > 0) goto again%d; }' % (a, len(st), len(st)),
          '{ int n = 0; do { n++; if (n & 1) continue; g2 += n; } while (n < %d); }' % R.randint(1,12), '{ int a = %s, b = %s; int t = a; a = b; b = t; g0 = a - b * 2; }' % (a,b),
          '{ unsigned x = %s; g0 += x / 10 + x %% 10; g1 -= x / %d; g2 ^= (int)x / %d - (int)x %% %d; }' % (a, R.choice([3,7,1000,60,641,0x10001]), R.choice([3,5,7,100,1000,12345]), R.choice([3,8,16,10,25])),
          '{ int i, j; for (i = 0; i < 4; i++) for (j = 0; j < 8; j++) m2[i][j] = i * %d + j - m2[(i + 1) & 3][j]; for (j = 7; j >= 0; j--) g1 += m2[j & 3][j]; }' % R.randint(-20,20),
          '{ char buf[24]; int n = 20, x = %s; buf[20] = 0; do { buf[--n] = "0123456789abcdef"[x & 15]; x = (x >> 4) & 0xfffffff; } while (x); g2 += len(buf + n); g0 += buf[n] * 3 + buf[19]; }' % a,
          'late1 += %s; late2 ^= late1; g0 += late2; g1 += late3[2];' % a, '{ struct S *s; for (s = sa; s < sa + 4; s++) { s->b += s->c; s->e[3] = s->b ^ s->a; s->h += s->e[%s & 15]; } }' % a,
          'nn.s[1] = sa[%s & 3]; nn.t[2] = nn.s[1].t; nn.s[0] = nn.s[1]; g2 += np->s[0].b + np->t[2].x;' % a, 'uz += %s; g0 += uz >= 5 && uz < 1000; g1 += (uz >> 3) %% 7; g2 += uz > 0xfffffff0u;' % a,
          'g0 = %s > %s ? 1 : 0; g1 += %s == %s; g2 += !(%s) + !!(%s);' % (a,b,b,c,a,c), 'if (%s & %d) g0++; if (!(%s & %d)) g1--; if ((%s & %s) == 0) g2 ^= 3;' % (a, R.choice([1,4,128,255,256,4096]), b, R.choice([2,16,64,129]), a, c),
          'g0 = %s << (%s & 31); g1 = (unsigned)%s >> (%s & 31); g2 = %s >> (%s & 31);' % (a,b,b,c,c,a)]))
    extra = 'void more(int k)\n{\n\t' + '\n\t'.join(st) + '\n}\nint late1 = 41; static int late2 = -5; char *late3 = "xyz";\n'
    i = base.index('struct T ft(')
    j = base.index('int main(void)')
    body = base[j:].replace('\t\tput(f', '\t\tmore(k); put(late1); put(late2); put(vg); put(uu.i); put(uz); put(nn.s[1].z); put(nn.t[1].x); put(m2[3][7]);\n\t\tput(f', 1)
    return base[:i] + pre + base[i:j] + extra + body


def run(*args, **options):
    return subprocess.run([str(a) for a in args], capture_output=True, **options)


def check(seed):
    source = DIR / f"{seed}.c"
    source.write_text((varied if seed & 1 else plain)(seed))
    pc, obj, image = (source.with_suffix(s) for s in (".pc", ".o", ".bin"))
    if run(CC, "-O0", "-w", "-fwrapv", "-fsigned-char", "-o", pc, source).returncode:
        return "generator"
    try:
        expected = run(pc, timeout=20).stdout
    except subprocess.TimeoutExpired:
        return "slow"
    made = run("./sh4cc", source, "-o", obj)
    if made.returncode:
        if b"too " in made.stdout + made.stderr or b"full" in made.stdout + made.stderr:
            return "too big"
        return "FAIL"
    run("./shlink", "-f", "bin", "-e", "_sim_start", "-o", image, "build/simrt.o",
        "build/softfp.o", obj)
    try:
        ok = run("build/sh4sim", image, timeout=60).stdout == expected
    except subprocess.TimeoutExpired:
        ok = False
    if not ok:
        return "FAIL"
    for path in (source, pc, obj, image):
        path.unlink()
    return "ok"


def main():
    first = int(sys.argv[1]) if len(sys.argv) > 1 else 1
    count = int(sys.argv[2]) if len(sys.argv) > 2 else 200
    DIR.mkdir(parents=True, exist_ok=True)
    totals = {}
    with ThreadPoolExecutor() as pool:
        seeds = range(first, first + count)
        for seed, result in zip(seeds, pool.map(check, seeds)):
            totals[result] = totals.get(result, 0) + 1
            if result == "FAIL":
                print("FAIL", DIR / f"{seed}.c")
    print("random programs:", totals)
    sys.exit("FAIL" in totals)


if __name__ == "__main__":
    main()
