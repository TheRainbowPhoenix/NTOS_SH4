/* OBJDUMP: look inside a SH4 object (SH4CC ELF .OBJ), a linked ELF, or a Neptune PE program (.EXE).
 *
 *   objdump [-h] [-t] [-r] [-d] [-s] [-l] [-i] [-w] file [function]
 *
 *   -h  headers: ELF sections, or PE header, sections, directories
 *   -t  symbol table (ELF)
 *   -r  relocations (ELF)
 *   -i  imports and exports (PE)
 *   -d  disassemble the code (all of it, or just the named function), with symbols, branch targets and literal pools
 *   -s  per-function summary: size, instructions, literal pool, frame, calls (sorted as in the file)
 *   -l  code-quality report: opcode histogram and counts of patterns a better compiler would not leave
 *       (mov.l of a small constant through the pool, delay-slot nops, store/reload pairs, mov rN,rN ...)
 *   -w  with -d: print the raw 16-bit opcode before each instruction
 *
 * Plain C: it builds with SH4CC on the device (cc objdump) and with any C compiler on the PC. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

typedef unsigned char u8;
typedef unsigned short u16;
typedef unsigned long u32;

static u8 *img;
static long imglen;
static int is_elf, is_pe;
static int o_h, o_t, o_r, o_d, o_s, o_l, o_i, o_w;
static char *want;

/* ------------------------------------------------------------------ reading */
static u32 be32(long o) { return ((u32)img[o] << 24) | ((u32)img[o + 1] << 16) | ((u32)img[o + 2] << 8) | img[o + 3]; }
static u32 be16(long o) { return ((u32)img[o] << 8) | img[o + 1]; }
static u32 le32(long o) { return ((u32)img[o + 3] << 24) | ((u32)img[o + 2] << 16) | ((u32)img[o + 1] << 8) | img[o]; }
static u32 le16(long o) { return ((u32)img[o + 1] << 8) | img[o]; }
static int ok(long o, long n) { return o >= 0 && n >= 0 && o + n <= imglen; }

/* the code to disassemble, as one flat region */
#define MAXSYM 4096
#define MAXREL 8192
#define MAXSEC 64
static char *symname[MAXSYM];
static u32 symval[MAXSYM];
static u32 symsize[MAXSYM];
static int symsec[MAXSYM], symtype[MAXSYM], symbind[MAXSYM];
static int nsym;
static long secoff[MAXSEC], secsize[MAXSEC];
static u32 secaddr[MAXSEC], secflags[MAXSEC];
static int sectype[MAXSEC];
static char *secnm[MAXSEC];
static int nsec;
static u32 reloff[MAXREL], relsym[MAXREL], reltype[MAXREL];
static long reladd[MAXREL];
static int relsec[MAXREL];
static int nrel;
static long codeoff, codelen;           /* the region being disassembled */
static u32 codebase;                    /* its address */
static int codesec = -1;

/* ------------------------------------------------------------------ ELF */
static void load_elf(void)
{
    long shoff = (long)be32(0x20), i, j;
    int shnum = (int)be16(0x30), shent = (int)be16(0x2E), shstr = (int)be16(0x32);
    long stroff = 0;
    if (!ok(shoff, (long)shnum * shent)) { printf("objdump: bad section table\n"); return; }
    if (shnum > MAXSEC) shnum = MAXSEC;
    if (shstr < shnum) stroff = (long)be32(shoff + (long)shstr * shent + 16);
    for (i = 0; i < shnum; i++) {
        long h = shoff + i * shent;
        secnm[i] = (char *)img + stroff + be32(h);
        sectype[i] = (int)be32(h + 4);
        secflags[i] = be32(h + 8);
        secaddr[i] = be32(h + 12);
        secoff[i] = (long)be32(h + 16);
        secsize[i] = (long)be32(h + 20);
    }
    nsec = shnum;
    for (i = 0; i < nsec; i++) {
        if (sectype[i] == 2) {                                   /* SHT_SYMTAB */
            long h = shoff + i * shent, link = (long)be32(h + 24), so, n, sn;
            so = secoff[link];
            n = secsize[i] / 16;
            for (j = 0; j < n && nsym < MAXSYM; j++) {
                long e = secoff[i] + j * 16;
                sn = (long)be32(e);
                symname[nsym] = (char *)img + so + sn;
                symval[nsym] = be32(e + 4);
                symsize[nsym] = be32(e + 8);
                symbind[nsym] = img[e + 12] >> 4;
                symtype[nsym] = img[e + 12] & 15;
                symsec[nsym] = (int)be16(e + 14);
                nsym++;
            }
        }
    }
    for (i = 0; i < nsec; i++) {
        if (sectype[i] == 4 || sectype[i] == 9) {                /* RELA, REL */
            long h = shoff + i * shent, tgt = (long)be32(h + 28), n, esz = sectype[i] == 4 ? 12 : 8;
            n = secsize[i] / esz;
            for (j = 0; j < n && nrel < MAXREL; j++) {
                long e = secoff[i] + j * esz;
                u32 info = be32(e + 4);
                reloff[nrel] = be32(e);
                relsym[nrel] = info >> 8;
                reltype[nrel] = info & 255;
                reladd[nrel] = esz == 12 ? (long)be32(e + 8) : 0;
                relsec[nrel] = (int)tgt;
                nrel++;
            }
        }
    }
}
static const char *relname(u32 t)
{
    if (t == 1) return "R_SH_DIR32";
    if (t == 2) return "R_SH_REL32";
    if (t == 3) return "R_SH_DIR8WPN";
    if (t == 4) return "R_SH_IND12W";
    if (t == 5) return "R_SH_DIR8WPL";
    return "R_SH_?";
}
static const char *symlabel(int i) { return symname[i] && symname[i][0] ? symname[i] : "(none)"; }

/* ------------------------------------------------------------------ PE */
static char pe_nm[MAXSEC][9];
static u32 pe_entry, pe_base, pe_dirs[32][2];
static int pe_ndirs;
static void pe_rva_section(u32 rva, long *fo)
{
    int i;
    *fo = -1;
    for (i = 0; i < nsec; i++)
        if (rva >= secaddr[i] && rva < secaddr[i] + (u32)(secsize[i] > 0 ? secsize[i] : 0)) { *fo = secoff[i] + (long)(rva - secaddr[i]); return; }
}
static void load_pe(void)
{
    long pe = (long)le32(0x3C), opt, sh;
    int i, nsh, osz;
    if (!ok(pe, 24 + 96) || img[pe] != 'P') { printf("objdump: not a PE file\n"); return; }
    nsh = (int)le16(pe + 6);
    osz = (int)le16(pe + 20);
    opt = pe + 24;
    pe_entry = le32(opt + 16);
    pe_base = le32(opt + 28);
    pe_ndirs = (int)le32(opt + 92);
    if (pe_ndirs > 16) pe_ndirs = 16;
    for (i = 0; i < pe_ndirs; i++) { pe_dirs[i][0] = le32(opt + 96 + i * 8); pe_dirs[i][1] = le32(opt + 100 + i * 8); }
    sh = opt + osz;
    if (nsh > MAXSEC) nsh = MAXSEC;
    for (i = 0; i < nsh; i++) {
        long h = sh + i * 40;
        memcpy(pe_nm[i], img + h, 8); pe_nm[i][8] = 0;
        secnm[i] = pe_nm[i];
        secsize[i] = (long)le32(h + 16);
        secaddr[i] = le32(h + 12);
        secoff[i] = (long)le32(h + 20);
        secflags[i] = le32(h + 36);
        sectype[i] = 0;
    }
    nsec = nsh;
}
static const char *dirname_[10] = { "export", "import", "resource", "exception", "security", "base reloc", "debug", "arch", "global ptr", "tls" };
static void pe_headers(void)
{
    long pe = (long)le32(0x3C);
    int i;
    printf("PE: machine %04lx, %d sections, optional header %d bytes, flags %04lx\n", le16(pe + 4), (int)le16(pe + 6), (int)le16(pe + 20), le16(pe + 22));
    printf("entry point  %08lx (rva)\nimage base   %08lx\nsubsystem    %ld (%s)\nsection alignment %lx, file alignment %lx\nimage size   %lu bytes, headers %lu\n",
           pe_entry, pe_base, le16(pe + 24 + 68), le16(pe + 24 + 68) == 2 ? "GUI" : le16(pe + 24 + 68) == 3 ? "console" : "?",
           le32(pe + 24 + 32), le32(pe + 24 + 36), le32(pe + 24 + 56), le32(pe + 24 + 60));
    for (i = 0; i < pe_ndirs && i < 10; i++)
        if (pe_dirs[i][0]) printf("directory %-10s rva %08lx size %lu\n", dirname_[i], pe_dirs[i][0], pe_dirs[i][1]);
    printf("\nidx name      rva      vsize/raw  fileoff  flags\n");
    for (i = 0; i < nsec; i++) printf("%2d  %-8s %08lx %9ld %8lx %08lx%s%s%s\n", i, secnm[i], secaddr[i], secsize[i], (u32)secoff[i], secflags[i],
                                     (secflags[i] & 0x20) ? " code" : "", (secflags[i] & 0x40) ? " data" : "", (secflags[i] & 0x80) ? " bss" : "");
}
static void pe_imports(void)
{
    long fo, e;
    int n = 0;
    if (pe_ndirs > 1 && pe_dirs[1][0]) {
        pe_rva_section(pe_dirs[1][0], &fo);
        if (fo >= 0) {
            printf("imports:\n");
            for (e = fo; ok(e, 20) && le32(e + 12); e += 20) {
                long nf;
                u32 thunk;
                pe_rva_section(le32(e + 12), &nf);
                printf("  %s\n", nf >= 0 ? (char *)img + nf : "?");
                pe_rva_section(le32(e) ? le32(e) : le32(e + 16), &nf);
                for (thunk = 0; nf >= 0 && ok(nf + thunk * 4, 4) && le32(nf + thunk * 4); thunk++) {
                    u32 v = le32(nf + thunk * 4);
                    long nm;
                    if (v & 0x80000000UL) printf("    ordinal %lu\n", v & 0xFFFF);
                    else { pe_rva_section(v + 2, &nm); printf("    %s\n", nm >= 0 ? (char *)img + nm : "?"); }
                }
            }
            n++;
        }
    }
    if (pe_ndirs > 0 && pe_dirs[0][0]) {
        pe_rva_section(pe_dirs[0][0], &fo);
        if (fo >= 0) {
            u32 cnt = le32(fo + 24), k;
            long names, ords, funcs, nm;
            printf("exports (%lu):\n", cnt);
            pe_rva_section(le32(fo + 32), &names);
            pe_rva_section(le32(fo + 36), &ords);
            pe_rva_section(le32(fo + 28), &funcs);
            for (k = 0; k < le32(fo + 24) && names >= 0; k++) {
                pe_rva_section(le32(names + k * 4), &nm);
                printf("  %08lx %s\n", funcs >= 0 ? le32(funcs + (long)le16(ords + k * 2) * 4) : 0UL, nm >= 0 ? (char *)img + nm : "?");
            }
            n++;
        }
    }
    if (!n) printf("no import or export directory\n");
}

/* ------------------------------------------------------------------ the SH4 disassembler */
/* the literal pool entries and branch targets found in the first pass */
#define MAXTGT 8192
static u32 tgt[MAXTGT];
static char tgtkind[MAXTGT];            /* 'l' long, 'w' word, 'b' branch/label */
static int ntgt;
static void add_tgt(u32 a, char k)
{
    int i;
    for (i = 0; i < ntgt; i++) if (tgt[i] == a) { if (k != 'b') tgtkind[i] = k; return; }
    if (ntgt < MAXTGT) { tgt[ntgt] = a; tgtkind[ntgt] = k; ntgt++; }
}
static char tgt_kind(u32 a)
{
    int i;
    for (i = 0; i < ntgt; i++) if (tgt[i] == a) return tgtkind[i];
    return 0;
}
static const char *symat(u32 addr, int *exact)
{
    int i, best = -1;
    for (i = 0; i < nsym; i++) {
        if (symname[i][0] == 0 || symtype[i] == 3 || symtype[i] == 4) continue;
        if (symsec[i] == 0 || symsec[i] >= 0xFF00) continue;
        if (is_elf && symsec[i] != codesec) continue;
        if (symval[i] <= addr && (best < 0 || symval[i] > symval[best] || (symval[i] == symval[best] && symbind[i] == 1 && symbind[best] != 1))) best = i;
    }
    if (best < 0) return 0;
    *exact = symval[best] == addr;
    return symname[best];
}
/* the symbol a relocation puts at section offset off (for literal words) */
static const char *reloc_at(long off, long *addend)
{
    int i;
    for (i = 0; i < nrel; i++)
        if (relsec[i] == codesec && (long)reloff[i] == off) { *addend = reladd[i]; return relsym[i] < (u32)nsym ? symlabel((int)relsym[i]) : "?"; }
    return 0;
}
static void fmtlabel(char *dst, u32 a)
{
    int ex;
    const char *s = symat(a, &ex);
    if (s && ex) sprintf(dst, "%s", s);
    else if (a >= codebase && a < codebase + (u32)codelen) sprintf(dst, ".L%lx", (unsigned long)a);
    else sprintf(dst, "0x%lx", (unsigned long)a);
}
#include "SH4DIS.H"

/* ------------------------------------------------------------------ disassembly output */
static u32 op_at(long i) { return be16(codeoff + i); }
static void first_pass(void)
{
    long i;
    ntgt = 0;
    for (i = 0; i + 1 < codelen; i += 2) {
        u32 t;
        char k;
        if (pcrel(op_at(i), codebase + (u32)i, &t, &k)) add_tgt(t, k);
    }
}
static int in_pool(long i)                          /* is code offset i a literal (so not an instruction)? */
{
    char k = tgt_kind(codebase + (u32)i);
    return k == 'l' || k == 'w';
}
static void do_disasm(void)
{
    long i;
    int on = want == 0;
    first_pass();
    for (i = 0; i + 1 < codelen; ) {
        u32 a = codebase + (u32)i;
        int ex = 0;
        const char *s = symat(a, &ex);
        if (s && ex && want && !strcmp(s, want)) on = 1;
        else if (s && ex && want && symtype[0] >= 0 && on && strcmp(s, want)) {
            int k;
            for (k = 0; k < nsym; k++) if (symname[k] == s && symsec[k] == codesec && symtype[k] != 4) break;
            if (k < nsym) on = 0;
        }
        if (s && ex && on) printf("\n%08lx <%s>:\n", (unsigned long)a, s);
        else if (on && tgt_kind(a) == 'b') printf("%08lx .L%lx:\n", (unsigned long)a, (unsigned long)a);
        if (in_pool(i)) {
            char k = tgt_kind(a);
            if (k == 'l' && i + 3 < codelen) {
                long ad;
                const char *r = is_elf ? reloc_at(i, &ad) : 0;
                if (on) {
                    if (r) printf("  %08lx:  .long %s%s%+ld\n", (unsigned long)a, r, ad ? "" : "", ad);
                    else printf("  %08lx:  .long 0x%08lx\n", (unsigned long)a, (unsigned long)be32(codeoff + i));
                }
                i += 4;
            } else {
                if (on) printf("  %08lx:  .word 0x%04lx\n", (unsigned long)a, (unsigned long)op_at(i));
                i += 2;
            }
            continue;
        }
        {
            u32 op = op_at(i);
            dis(op, a);
            if (on) {
                char note[100];
                u32 t;
                char k;
                note[0] = 0;
                if ((op >> 12) == 0xD && pcrel(op, a, &t, &k) && t >= codebase && t + 4 <= codebase + (u32)codelen) {         /* what the literal is */
                    long ad;
                    const char *r = is_elf ? reloc_at((long)(t - codebase), &ad) : 0;
                    if (r) sprintf(note, " ; =%s%+ld", r, ad);
                    else sprintf(note, " ; =0x%lx", (unsigned long)be32(codeoff + (long)(t - codebase)));
                }
                if (o_w) printf("  %08lx:  %04lx   %s%s\n", (unsigned long)a, (unsigned long)op, out, note);
                else printf("  %08lx:  %s%s\n", (unsigned long)a, out, note);
            }
        }
        i += 2;
    }
}

/* ------------------------------------------------------------------ per-function summary and code quality */
#define MAXFN 1024
static u32 fn_addr[MAXFN];
static char *fn_name[MAXFN];
static int nfn;
static void find_functions(void)
{
    int i, j;
    nfn = 0;
    for (i = 0; i < nsym && nfn < MAXFN; i++) {
        if (symname[i][0] == 0 || symtype[i] == 3 || symtype[i] == 4) continue;
        if (is_elf && symsec[i] != codesec) continue;
        if (symval[i] < codebase || symval[i] >= codebase + (u32)codelen) continue;
        for (j = 0; j < nfn; j++) if (fn_addr[j] == symval[i]) break;
        if (j < nfn) { if (symbind[i] == 1) fn_name[j] = symname[i]; continue; }
        fn_addr[nfn] = symval[i]; fn_name[nfn] = symname[i]; nfn++;
    }
    for (i = 0; i < nfn; i++)                                            /* sort by address */
        for (j = i + 1; j < nfn; j++)
            if (fn_addr[j] < fn_addr[i]) { u32 ta = fn_addr[i]; char *tn = fn_name[i]; fn_addr[i] = fn_addr[j]; fn_name[i] = fn_name[j]; fn_addr[j] = ta; fn_name[j] = tn; }
}
static long hist[256];
static char *hname[256];
static int nh;
static void count_mn(void)
{
    char m[24];
    int k = 0, h;
    while (out[k] && out[k] != ' ' && k < 23) { m[k] = out[k]; k++; }
    m[k] = 0;
    for (h = 0; h < nh; h++) if (!strcmp(hname[h], m)) { hist[h]++; return; }
    if (nh < 256) { hname[nh] = (char *)malloc(strlen(m) + 1); strcpy(hname[nh], m); hist[nh] = 1; nh++; }
}
static void do_summary(int quality)
{
    long i;
    long insn = 0, nops = 0, dnops = 0, pool = 0, smallpool = 0, movrr = 0, spill = 0, selfmov = 0, bra_next = 0, calls = 0, extx = 0, addz = 0, cmpz = 0, frames = 0;
    long fninsn[MAXFN], fnpool[MAXFN], fnframe[MAXFN], fncalls[MAXFN];
    int f = -1, h;
    u32 prev = 0, prev2 = 0;
    int prevdelay = 0;
    find_functions();
    first_pass();
    for (h = 0; h < MAXFN; h++) fninsn[h] = fnpool[h] = fnframe[h] = fncalls[h] = 0;
    for (i = 0; i + 1 < codelen; ) {
        u32 a = codebase + (u32)i, op;
        while (f + 1 < nfn && fn_addr[f + 1] <= a) f++;
        if (in_pool(i)) {
            char k = tgt_kind(a);
            long step = (k == 'l' && i + 3 < codelen) ? 4 : 2;
            pool += step;
            if (f >= 0) fnpool[f] += step;
            if (k == 'l' && i + 3 < codelen && is_elf) {
                long ad;
                if (!reloc_at(i, &ad)) {                /* a constant that did not need the pool */
                    long v = (long)be32(codeoff + i);
                    if (v >= -128 && v <= 127) smallpool++;
                } else { }
            } else if (k == 'l' && i + 3 < codelen) {
                long v = (long)be32(codeoff + i);
                if (v >= -128 && v <= 127) smallpool++;
            }
            i += step;
            prev2 = prev; prev = 0xFFFFFFFFUL; prevdelay = 0;
            continue;
        }
        op = op_at(i);
        dis(op, a);
        count_mn();
        insn++;
        if (f >= 0) fninsn[f]++;
        if (op == 0x0009) { nops++; if (prevdelay) dnops++; }
        if ((op >> 12) == 0x6 && (op & 15) == 3 && ((op >> 8) & 15) == ((op >> 4) & 15)) selfmov++;
        if ((op >> 12) == 0x6 && (op & 15) == 3) movrr++;
        if ((op & 0xF0FF) == 0x400B || (op >> 12) == 0xB) { calls++; if (f >= 0) fncalls[f]++; }
        if ((op >> 12) == 0x7 && (op & 255) == 0) addz++;
        if ((op & 0xFF00) == 0x8800 && (op & 255) == 0) cmpz++;
        if ((op >> 12) == 0x7 && ((op >> 8) & 15) == 15 && (op & 0x80) && f >= 0 && fnframe[f] == 0) { fnframe[f] = -sx8(op & 255); frames++; }
        /* the same extension twice in a row: extu.b r1,r1 ; extu.b r1,r1 */
        if (prev != 0xFFFFFFFFUL && (op >> 12) == 0x6 && (op & 15) >= 12 && (prev >> 12) == 0x6 && (prev & 15) == (op & 15) && ((prev >> 8) & 15) == ((op >> 4) & 15)) extx++;
        /* store to a stack slot, then reload from the same slot at once: mov.l rn,@(d,r15) ; mov.l @(d,r15),rm  (r15 is addressed with 0x1nFd / 0x5mFd) */
        if (prev != 0xFFFFFFFFUL && (prev >> 12) == 0x1 && ((prev >> 8) & 15) == 15 && (op >> 12) == 0x5 && ((op >> 4) & 15) == 15 && (op & 15) == (prev & 15)) spill++;
        /* a branch to the very next instruction */
        if ((op >> 12) == 0xA && sx12(op & 0xFFF) == 0 && i + 4 <= codelen) bra_next++;
        prevdelay = has_delay(op);
        prev2 = prev; prev = op;
        i += 2;
    }
    (void)prev2;
    if (o_s) {
        printf("%-34s %8s %6s %6s %6s %6s\n", "function", "address", "bytes", "insns", "pool", "frame");
        for (h = 0; h < nfn; h++) {
            u32 end = h + 1 < nfn ? fn_addr[h + 1] : codebase + (u32)codelen;
            printf("%-34s %08lx %6lu %6ld %6ld %6ld\n", fn_name[h], (unsigned long)fn_addr[h], (unsigned long)(end - fn_addr[h]), fninsn[h], fnpool[h], fnframe[h]);
        }
        printf("\n");
    }
    printf("code %ld bytes: %ld instructions, %ld literal-pool bytes (%ld%%), %d functions\n", codelen, insn, pool, codelen ? pool * 100 / codelen : 0, nfn);
    if (quality) {
        printf("\nopcode histogram:\n");
        for (i = 0; i < nh; i++) {                                   /* selection sort, top 24 */
            long best = i, j;
            for (j = i + 1; j < nh; j++) if (hist[j] > hist[best]) best = j;
            if (best != i) { long tc = hist[i]; char *tn = hname[i]; hist[i] = hist[best]; hname[i] = hname[best]; hist[best] = tc; hname[best] = tn; }
            if (i < 24) printf("  %-10s %6ld  %2ld%%\n", hname[i], hist[i], insn ? hist[i] * 100 / insn : 0);
        }
        printf("\ncode quality (lower is better):\n");
        printf("  nop in a delay slot            %6ld   (%ld nops in all)\n", dnops, nops);
        printf("  mov.l of a value in -128..127  %6ld   (mov #imm would do, 2 bytes instead of 6)\n", smallpool);
        printf("  mov rN,rN                      %6ld\n", selfmov);
        printf("  register-to-register moves     %6ld   (%ld%% of instructions)\n", movrr, insn ? movrr * 100 / insn : 0);
        printf("  stack store then reload        %6ld   (mov.l rn,@(d,r15) then @(d,r15),rm)\n", spill);
        printf("  repeated extend of one reg     %6ld\n", extx);
        printf("  add #0 / cmp/eq #0,r0          %6ld / %ld\n", addz, cmpz);
        printf("  bra to the next instruction    %6ld\n", bra_next);
        printf("  calls                          %6ld   in %ld functions with a frame\n", calls, frames);
    }
}

/* ------------------------------------------------------------------ main */
static void elf_headers(void)
{
    int i;
    printf("ELF: type %ld machine %ld entry %08lx, %d sections\n", be16(0x10), be16(0x12), be32(0x18), nsec);
    printf("idx name             type  addr     offset   size     flags\n");
    for (i = 0; i < nsec; i++)
        printf("%2d  %-16s %4d  %08lx %08lx %08lx %02lx%s\n", i, secnm[i], sectype[i], secaddr[i], (u32)secoff[i], (u32)secsize[i], secflags[i], (secflags[i] & 4) ? " code" : "");
}
int main(int argc, char **argv)
{
    FILE *f;
    char *path = 0;
    int i;
    for (i = 1; i < argc; i++) {
        if (argv[i][0] == '-' && argv[i][1]) {
            char *p = argv[i] + 1;
            for (; *p; p++) {
                if (*p == 'h') o_h = 1; else if (*p == 't') o_t = 1; else if (*p == 'r') o_r = 1; else if (*p == 'd') o_d = 1;
                else if (*p == 's') o_s = 1; else if (*p == 'l') o_l = 1; else if (*p == 'i') o_i = 1; else if (*p == 'w') o_w = 1;
                else { printf("objdump: unknown option -%c\n", *p); return 2; }
            }
        } else if (!path) path = argv[i];
        else want = argv[i];
    }
    if (!path) {
        printf("usage: objdump [-h] [-t] [-r] [-i] [-d] [-w] [-s] [-l] file [function]\n");
        return 2;
    }
    if (!(o_h || o_t || o_r || o_d || o_s || o_l || o_i)) o_h = o_s = 1;
    f = fopen(path, "rb");
    if (!f) { printf("objdump: cannot open %s\n", path); return 1; }
    fseek(f, 0, 2);
    imglen = ftell(f);
    fseek(f, 0, 0);
    img = (u8 *)malloc((size_t)imglen + 16);
    if (!img) { printf("objdump: out of memory\n"); return 1; }
    if ((long)fread(img, 1, (size_t)imglen, f) != imglen) { printf("objdump: read error\n"); return 1; }
    fclose(f);
    memset(img + imglen, 0, 16);
    if (imglen > 0x34 && img[0] == 0x7F && img[1] == 'E' && img[2] == 'L' && img[3] == 'F') is_elf = 1;
    else if (imglen > 0x40 && img[0] == 'M' && img[1] == 'Z') is_pe = 1;
    else { printf("objdump: %s is neither an ELF object nor a PE program\n", path); return 1; }
    if (is_elf) load_elf(); else load_pe();
    /* the code: .text of an ELF (or the first executable section), the code section of a PE */
    for (i = 0; i < nsec; i++) {
        int code = is_elf ? ((secflags[i] & 4) && sectype[i] == 1) : (secflags[i] & 0x20) != 0;
        if (code && secsize[i] > 0) { codesec = i; break; }
    }
    if (codesec >= 0) {
        codeoff = secoff[codesec]; codelen = secsize[codesec];
        if (is_pe && ok(codeoff, 0) && codeoff + codelen > imglen) codelen = imglen - codeoff;
        codebase = is_pe ? pe_base + secaddr[codesec] : secaddr[codesec];
        if (is_pe) {                                 /* the entry point is the only symbol a PE has */
            symname[0] = "_entry"; symval[0] = pe_base + pe_entry; symsize[0] = 0; symsec[0] = codesec; symtype[0] = 2; symbind[0] = 1; nsym = 1;
        }
    }
    if (o_h) { if (is_elf) elf_headers(); else pe_headers(); }
    if (o_i && is_pe) pe_imports();
    if (o_t && is_elf) {
        int s;
        printf("\n%-5s %-8s %5s %-4s %-5s %s\n", "idx", "value", "size", "bind", "sec", "name");
        for (s = 0; s < nsym; s++) printf("%5d %08lx %5lu %-4s %5d %s\n", s, symval[s], symsize[s], symbind[s] == 1 ? "G" : symbind[s] == 2 ? "W" : "L", symsec[s], symlabel(s));
    }
    if (o_r && is_elf) {
        int r;
        printf("\n%-14s %-8s %-14s %s\n", "section", "offset", "type", "symbol+addend");
        for (r = 0; r < nrel; r++)
            printf("%-14s %08lx %-14s %s%+ld\n", relsec[r] < nsec ? secnm[relsec[r]] : "?", (unsigned long)reloff[r], relname(reltype[r]), relsym[r] < (u32)nsym ? symlabel((int)relsym[r]) : "?", reladd[r]);
    }
    if (codesec < 0) { if (o_d || o_s || o_l) printf("no code section\n"); return 0; }
    if (o_d) do_disasm();
    if (o_s || o_l) { printf("\n"); do_summary(o_l); }
    return 0;
}
