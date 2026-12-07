/* DBG: an on-device debugger that lives in the program it debugs.  Build with  cc -g prog  (CC compiles the program with
 * -Dmain=user_main, links DBG.OBJ, which has the real main, and writes PROG.MAP with shlink -M).
 *
 *   The kernel (hal/sh/cpu.c) delivers a breakpoint (TRAPA #0x2D) or a fault to the handler registered with
 *   TRAPA #0x2B and puts the registers on the stack as a struct ctx; the handler ends with TRAPA #0x2C.
 *   A breakpoint is a TRAPA written over an instruction (the page is made writable for a moment); stepping plants
 *   breakpoints on the instructions that can follow (the decoder is neptune/tc/SH4DIS.H, shared with OBJDUMP).
 *
 *   Commands at the "dbg>" prompt (numbers are hex; a name is looked up in PROG.MAP with or without its underscore):
 *     s            step one instruction (into calls)        n   step, over calls
 *     c            continue                                  q   end the program
 *     b ADDR|NAME  breakpoint        bl  list        d N  delete breakpoint N
 *     r            registers         r REG VALUE   (r0..r15, pc, pr)
 *     i [ADDR [N]] disassemble (default: at pc)              x ADDR [N]  dump bytes     w ADDR VALUE  store a word
 *     bt           words on the stack that look like return addresses
 *   The program starts stopped at its main. A fault stops here too (the registers are those of the failing instruction).
 *   From source: #include <dbg.h>, dbg_break() stops there.
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

typedef unsigned char u8;
typedef unsigned short u16;
typedef unsigned long u32;

struct ctx {
    u32 r[16], pc, pr, gbr, macl, mach, sr, event, address;
};

int NtProtectVirtualMemory();
int NtFlushInstructionCache();
int user_main(int argc, char **argv);

/* TRAPA #0x2B (install the handler in r4), #0x2D (break), #0x2C (continue from the context in r4) */
__asm__ int dbg_install()
{
    "        .data.w 0xC32B"
    "        rts"
    "        nop"
}
__asm__ int dbg_break()
{
    "        .data.w 0xC32D"
    "        rts"
    "        nop"
}
__asm__ int dbg_resume()
{
    "        .data.w 0xC32C"
    "        rts"
    "        nop"
}

/* TRAPA #0x2A: the user break controller: (-1) probe, (0) off, (1, addr) break after the instruction at addr,
 * (2, addr, 1|2|3) watch reads/writes of addr, (3) single-step in hardware */
__asm__ int dbg_ubc()
{
    "        .data.w 0xC32A"
    "        rts"
    "        nop"
}
static int hw_ok, hw_stepping;

#define TRAP 0xC32D
#define MAXBP 16
#define MAXSYM 1500

static u32 bp_addr[MAXBP];
static u16 bp_orig[MAXBP];
static int bp_used[MAXBP];
static u32 tmp_addr[2];
static u16 tmp_orig[2];
static int tmp_n;
static int bp_in[16];            /* this user breakpoint is in memory */
static int cont_pending;         /* continuing: one instruction was stepped over a breakpoint, now plant them all */
static int quiet_stop;
static int started;

static char sym_pool[24000];
static int sym_pool_n;
static char *sym_name[MAXSYM];
static u32 sym_addr[MAXSYM];
static int nsym;
static int in_command;
static struct ctx *cur_ctx;
static int cur_fault, nested;

/* ---------------------------------------------------------------- symbols */
static void load_map(const char *prog)
{
    char path[80], line[100];
    FILE *f;
    int n = 0, i;
    while (prog[n] && n < 70)
        n++;
    memcpy(path, prog, n);
    path[n] = 0;
    for (i = n - 1; i > 0 && path[i] != '.' && path[i] != '\\'; i--)
        ;
    if (path[i] == '.')
        n = i;
    strcpy(path + n, ".MAP");
    f = fopen(path, "r");
    if (!f)
        return;
    while (fgets(line, sizeof line, f) && nsym < MAXSYM) {
        u32 a = 0;
        char *p = line;
        int len;
        while ((*p >= '0' && *p <= '9') || (*p >= 'a' && *p <= 'f')) {
            a = a * 16 + (*p <= '9' ? *p - '0' : *p - 'a' + 10);
            p++;
        }
        if (*p != ' ')
            continue;
        p++;
        len = 0;
        while (p[len] && p[len] != '\n' && p[len] != '\r')
            len++;
        if (sym_pool_n + len + 1 > (int)sizeof sym_pool)
            break;
        memcpy(sym_pool + sym_pool_n, p, len);
        sym_pool[sym_pool_n + len] = 0;
        sym_name[nsym] = sym_pool + sym_pool_n;
        sym_addr[nsym++] = a;
        sym_pool_n += len + 1;
    }
    fclose(f);
    {   /* the map has link addresses; the image was loaded somewhere else */
        u32 m;
        if (sym_find("user_main", &m)) {
            u32 delta = (u32)user_main - m;
            for (i = 0; i < nsym; i++)
                sym_addr[i] += delta;
        }
    }
}
static int sym_find(const char *name, u32 *addr)
{
    int i;
    for (i = 0; i < nsym; i++)
        if (!strcmp(sym_name[i], name) || (sym_name[i][0] == '_' && !strcmp(sym_name[i] + 1, name))) {
            *addr = sym_addr[i];
            return 1;
        }
    return 0;
}
static const char *sym_at(u32 a, u32 *off)
{
    int i, best = -1;
    for (i = 0; i < nsym; i++)
        if (sym_addr[i] <= a && (best < 0 || sym_addr[i] > sym_addr[best]))
            best = i;
    if (best < 0 || a - sym_addr[best] > 0x4000)
        return 0;
    *off = a - sym_addr[best];
    return sym_name[best];
}
static void fmtlabel(char *dst, u32 a)
{
    u32 off;
    const char *s = sym_at(a, &off);
    if (s && off == 0)
        sprintf(dst, "%s", s);
    else if (s)
        sprintf(dst, "%s+0x%lx", s, (unsigned long)off);
    else
        sprintf(dst, "0x%lx", (unsigned long)a);
}
#include "tc/SH4DIS.H"

/* ---------------------------------------------------------------- code patching */
static int poke16(u32 addr, u16 v)
{
    int base = (int)(addr & ~4095UL), size = 4096, old = 0;
    if (NtProtectVirtualMemory(-1, &base, &size, 4, &old) < 0) {
        /* not in a protected region: write it and see */
    }
    *(volatile u16 *)addr = v;
    NtFlushInstructionCache(-1, (void *)addr, 2);
    if (old) {
        base = (int)(addr & ~4095UL);
        size = 4096;
        NtProtectVirtualMemory(-1, &base, &size, old, &old);
    }
    return 1;
}
static int is_tmp(u32 a)
{
    int i;
    for (i = 0; i < tmp_n; i++)
        if (tmp_addr[i] == a)
            return 1;
    return 0;
}
/* put the user breakpoints in memory, except the one at skip (the instruction about to run) and where a step stop is */
static void plant_user(u32 skip)
{
    int i;
    for (i = 0; i < MAXBP; i++)
        if (bp_used[i] && !bp_in[i] && bp_addr[i] != skip && !is_tmp(bp_addr[i])) {
            bp_orig[i] = *(u16 *)bp_addr[i];
            poke16(bp_addr[i], TRAP);
            bp_in[i] = 1;
        }
}
static void unplant_user(void)
{
    int i;
    for (i = MAXBP - 1; i >= 0; i--)
        if (bp_in[i]) {
            poke16(bp_addr[i], bp_orig[i]);
            bp_in[i] = 0;
        }
}
static void plant_tmp(u32 a)
{
    int i;
    for (i = 0; i < tmp_n; i++)
        if (tmp_addr[i] == a)
            return;
    if (tmp_n >= 2)
        return;
    tmp_addr[tmp_n] = a;
    tmp_orig[tmp_n] = *(u16 *)a;
    poke16(a, TRAP);
    tmp_n++;
}
static void unplant_tmp(void)
{
    while (tmp_n > 0) {
        tmp_n--;
        poke16(tmp_addr[tmp_n], tmp_orig[tmp_n]);
    }
}
static int bp_index(u32 a)
{
    int i;
    for (i = 0; i < MAXBP; i++)
        if (bp_used[i] && bp_addr[i] == a)
            return i;
    return -1;
}

/* ---------------------------------------------------------------- what runs next */
/* the addresses an instruction can lead to; over: calls count as one instruction (return address) */
static int successors(struct ctx *c, u32 pc, int over, u32 *out2)
{
    u32 op = *(u16 *)pc, hi = op >> 12, n = (op >> 8) & 15, m;
    if (hi == 0xA) {
        out2[0] = pc + 4 + (u32)(sx12(op & 0xFFF) * 2);
        return 1;
    }
    if (hi == 0xB) {
        out2[0] = over ? pc + 4 : pc + 4 + (u32)(sx12(op & 0xFFF) * 2);
        return 1;
    }
    if (hi == 0x8) {
        m = n;
        if (m == 9 || m == 11 || m == 13 || m == 15) {
            out2[0] = pc + 4 + (u32)(sx8(op & 0xFF) * 2);
            out2[1] = pc + (m >= 13 ? 4 : 2);
            return 2;
        }
    }
    if (hi == 0x4 && (op & 0xF0FF) == 0x400B) {                  /* jsr @rn */
        out2[0] = over ? pc + 4 : c->r[n];
        return 1;
    }
    if (hi == 0x4 && (op & 0xF0FF) == 0x402B) {                  /* jmp @rn */
        out2[0] = c->r[n];
        return 1;
    }
    if (op == 0x000B) {                                          /* rts */
        out2[0] = c->pr;
        return 1;
    }
    if (hi == 0x0 && (op & 0xF0FF) == 0x0023) {                  /* braf rn */
        out2[0] = pc + 4 + c->r[n];
        return 1;
    }
    if (hi == 0x0 && (op & 0xF0FF) == 0x0003) {                  /* bsrf rn */
        out2[0] = over ? pc + 4 : pc + 4 + c->r[n];
        return 1;
    }
    out2[0] = pc + 2;
    return 1;
}

/* ---------------------------------------------------------------- the prompt */
static u32 parse_num(const char *s, int *ok)
{
    u32 v = 0;
    *ok = 0;
    if (s[0] == '0' && (s[1] == 'x' || s[1] == 'X'))
        s += 2;
    for (; *s; s++) {
        int d = *s >= '0' && *s <= '9' ? *s - '0' : (*s | 32) >= 'a' && (*s | 32) <= 'f' ? (*s | 32) - 'a' + 10 : -1;
        if (d < 0) {
            *ok = 0;
            return 0;
        }
        v = v * 16 + d;
        *ok = 1;
    }
    return v;
}
static int parse_addr(const char *s, u32 *a)
{
    int ok;
    *a = parse_num(s, &ok);
    if (ok)
        return 1;
    return sym_find(s, a);
}
static void show_where(u32 pc)
{
    char lab[80];
    fmtlabel(lab, pc);
    dis(*(u16 *)pc, pc);
    printf("%08lx <%s>: %s\n", (unsigned long)pc, lab, out);
}
static void show_regs(struct ctx *c)
{
    int i;
    for (i = 0; i < 16; i++) {
        printf("r%-2d=%08lx ", i, (unsigned long)c->r[i]);
        if ((i & 3) == 3)
            printf("\n");
    }
    printf("pc =%08lx pr =%08lx sr =%08lx T=%d\n", (unsigned long)c->pc, (unsigned long)c->pr, (unsigned long)c->sr, (int)(c->sr & 1));
}
static void list_dis(u32 a, int n)
{
    int i;
    char lab[80];
    for (i = 0; i < n; i++, a += 2) {
        fmtlabel(lab, a);
        dis(*(u16 *)a, a);
        printf("%08lx %s: %s\n", (unsigned long)a, lab, out);
    }
}
static void dump(u32 a, int n)
{
    int i, k;
    for (i = 0; i < n; i += 8) {
        printf("%08lx ", (unsigned long)(a + i));
        for (k = 0; k < 8 && i + k < n; k++)
            printf("%02x ", ((u8 *)a)[i + k]);
        printf("\n");
    }
}
static u32 *reg_ref(struct ctx *c, const char *name)
{
    int ok;
    if (!strcmp(name, "pc"))
        return &c->pc;
    if (!strcmp(name, "pr"))
        return &c->pr;
    if (!strcmp(name, "sr"))
        return &c->sr;
    if (name[0] == 'r') {
        int i = 0;
        const char *p = name + 1;
        if (!*p)
            return 0;
        for (; *p >= '0' && *p <= '9'; p++)
            i = i * 10 + *p - '0';
        if (!*p && i < 16)
            return &c->r[i];
    }
    (void)ok;
    return 0;
}
/* commands until one resumes: returns 1 (step), 2 (next), 3 (continue), 4 (quit) */
static int prompt(struct ctx *c, int fault)
{
    char line[100], *a1, *a2, *a3;
    int n;
    for (;;) {
        u32 x, y;
        in_command = 1;
        printf("dbg> ");
        fflush(stdout);
        if (!fgets(line, sizeof line, stdin)) {
            in_command = 0;
            return 4;
        }
        for (n = 0; line[n]; n++)
            if (line[n] == '\n' || line[n] == '\r')
                line[n] = 0;
        a1 = a2 = a3 = 0;
        {
            char *p = line;
            while (*p == ' ')
                p++;
            if (!*p) {
                in_command = 0;
                return fault ? 4 : 1;                 /* a bare Enter steps */
            }
            a1 = p;
            while (*p && *p != ' ')
                p++;
            if (*p) {
                *p++ = 0;
                while (*p == ' ')
                    p++;
                if (*p) {
                    a2 = p;
                    while (*p && *p != ' ')
                        p++;
                    if (*p) {
                        *p++ = 0;
                        while (*p == ' ')
                            p++;
                        if (*p)
                            a3 = p;
                    }
                }
            }
        }
        in_command = 1;
        if (!strcmp(a1, "s") || !strcmp(a1, "n")) {
            if (fault) {
                printf("the program cannot go on after a fault\n");
                continue;
            }
            in_command = 0;
            return a1[0] == 's' ? 1 : 2;
        }
        if (!strcmp(a1, "c")) {
            if (fault) {
                printf("the program cannot go on after a fault\n");
                continue;
            }
            in_command = 0;
            return 3;
        }
        if (!strcmp(a1, "q")) {
            in_command = 0;
            return 4;
        }
        if (!strcmp(a1, "r")) {
            if (a2 && a3) {
                u32 *p = reg_ref(c, a2);
                int ok;
                u32 v = parse_num(a3, &ok);
                if (p && ok)
                    *p = v;
                else
                    printf("r REG VALUE\n");
            }
            show_regs(c);
            continue;
        }
        if (!strcmp(a1, "b")) {
            int i;
            if (!a2 || !parse_addr(a2, &x)) {
                printf("b ADDR|NAME\n");
                continue;
            }
            if (bp_index(x) >= 0) {
                printf("already set\n");
                continue;
            }
            for (i = 0; i < MAXBP && bp_used[i]; i++)
                ;
            if (i == MAXBP) {
                printf("too many breakpoints\n");
                continue;
            }
            bp_used[i] = 1;
            bp_addr[i] = x;
            printf("breakpoint %d at %08lx\n", i, (unsigned long)x);
            continue;
        }
        if (!strcmp(a1, "bl")) {
            int i;
            char lab[80];
            for (i = 0; i < MAXBP; i++)
                if (bp_used[i]) {
                    fmtlabel(lab, bp_addr[i]);
                    printf("%2d %08lx %s\n", i, (unsigned long)bp_addr[i], lab);
                }
            continue;
        }
        if (!strcmp(a1, "d")) {
            int ok;
            u32 i = a2 ? parse_num(a2, &ok) : 99;
            if (i < MAXBP && bp_used[i])
                bp_used[i] = 0;
            else
                printf("d N\n");
            continue;
        }
        if (!strcmp(a1, "i")) {
            int ok;
            x = c->pc;
            if (a2 && !parse_addr(a2, &x)) {
                printf("i [ADDR [N]]\n");
                continue;
            }
            y = a3 ? parse_num(a3, &ok) : 10;
            list_dis(x & ~1UL, (int)(y > 60 ? 60 : y));
            continue;
        }
        if (!strcmp(a1, "x")) {
            int ok;
            if (!a2 || !parse_addr(a2, &x)) {
                printf("x ADDR [N]\n");
                continue;
            }
            y = a3 ? parse_num(a3, &ok) : 32;
            dump(x, (int)(y > 256 ? 256 : y));
            continue;
        }
        if (!strcmp(a1, "w")) {
            int ok;
            if (!a2 || !a3 || !parse_addr(a2, &x)) {
                printf("w ADDR VALUE\n");
                continue;
            }
            y = parse_num(a3, &ok);
            *(u32 *)(x & ~3UL) = y;
            continue;
        }
        if (!strcmp(a1, "bt")) {
            u32 sp = c->r[15], k;
            int shown = 0;
            printf("pr = ");
            show_where(c->pr);
            for (k = 0; k < 256 && shown < 8; k++) {
                u32 v = ((u32 *)sp)[k], off;
                if (v > 0x400000 && v < 0x08000000 && (v & 1) == 0 && sym_at(v, &off) && *(u16 *)(v - 4) != 0) {
                    u32 op = *(u16 *)(v - 4);
                    if ((op & 0xF0FF) == 0x400B || (op >> 12) == 0xB) {
                        printf("  sp+%lx: ", (unsigned long)(k * 4));
                        show_where(v - 4);
                        shown++;
                    }
                }
            }
            continue;
        }
        if (!strcmp(a1, "l")) {                       /* 32-bit read, or write with a value (device registers too) */
            if (!a2 || !parse_addr(a2, &x)) {
                printf("l ADDR [VALUE]\n");
                continue;
            }
            if (a3) {
                int ok2;
                *(volatile u32 *)x = parse_num(a3, &ok2);
            }
            printf("%08lx: %08lx\n", (unsigned long)x, (unsigned long)*(volatile u32 *)x);
            continue;
        }
        if (!strcmp(a1, "hb") || !strcmp(a1, "wa") || !strcmp(a1, "hc")) {
            if (!hw_ok) {
                printf("no UBC here\n");
                continue;
            }
            if (a1[0] == 'h' && a1[1] == 'c') {
                dbg_ubc(0, 0, 0);
                printf("hardware breakpoints cleared\n");
                continue;
            }
            if (!a2 || !parse_addr(a2, &x)) {
                printf("%s ADDR|NAME\n", a1);
                continue;
            }
            if (a1[0] == 'h')
                dbg_ubc(1, x, 0);
            else
                dbg_ubc(2, x, a3 ? (a3[0] == 'r' && !a3[1] ? 1 : a3[0] == 'w' ? 2 : 3) : 3);
            printf("%s at %08lx\n", a1[0] == 'h' ? "hardware breakpoint (stops after the instruction)" : "watchpoint (stops after the access)", (unsigned long)x);
            continue;
        }
        printf("s n c q  b bl d  hb wa hc  r  i x w  bt\n");
    }
}

/* ---------------------------------------------------------------- the handler the kernel enters */
void dbg_trap(struct ctx *c)
{
    u32 nxt[2];
    int i, action, fault = c->event != 0x160 && c->event != 0x1E0, reported = 0;
    if (in_command) {                    /* a bad address inside a command: say so and ask again (this stack stays) */
        printf("cannot access memory (fault %03lx at %08lx)\n", (unsigned long)c->event, (unsigned long)c->address);
        if (++nested > 30)
            exit(1);
        c = cur_ctx;
        fault = cur_fault;
        goto again;
    }
    unplant_tmp();
    if (!fault && c->event == 0x160 && *(u16 *)c->pc == TRAP && bp_index(c->pc) < 0)
        c->pc += 2;                      /* a TRAPA that is part of the program (dbg_break) */
    if (cont_pending && !fault && bp_index(c->pc) < 0) {      /* stepped off a breakpoint: carry on with all planted */
        cont_pending = 0;
        plant_user(0xFFFFFFFFUL);
        dbg_resume(c);
    }
    cont_pending = 0;
    unplant_user();
    /* the stop */
    if (fault)
        printf("\nFAULT %03lx, address %08lx\n", (unsigned long)c->event, (unsigned long)c->address);
    else if (c->event == 0x1E0 && (c->address & 2))
        printf("\nwatchpoint: an access just happened (before pc)\n");
    else if (c->event == 0x1E0 && (c->address & 1) && !hw_stepping)
        printf("\nhardware breakpoint (the instruction before pc just ran)\n");
    else if (bp_index(c->pc) >= 0)
        printf("\nbreakpoint %d\n", bp_index(c->pc));
    show_where(c->pc);
    reported = 1;
    (void)reported;
    cur_ctx = c;
    cur_fault = fault;
    nested = 0;
again:
    action = prompt(c, fault);
    if (action == 4) {
        printf("program ended by the debugger\n");
        exit(1);
    }
    hw_stepping = 0;
    if (hw_ok && action == 1) {           /* the hardware steps: nothing to plant */
        hw_stepping = 1;
        dbg_ubc(3, c->pc, 0);
        cont_pending = 0;
        dbg_resume(c);
    }
    /* run one instruction without breakpoints (the one under the stop may be a breakpoint), then decide */
    i = successors(c, c->pc, action == 2, nxt);
    while (i > 0)
        plant_tmp(nxt[--i]);
    if (action == 3)
        cont_pending = 1;
    else
        plant_user(c->pc);            /* a step can run into a breakpoint of its own */
    dbg_resume(c);
}

int main(int argc, char **argv)
{
    u32 a = (u32)user_main;
    load_map(argc > 0 ? argv[0] : "PROG");
    dbg_install(dbg_trap);
    hw_ok = dbg_ubc(-1, 0, 0);
    printf("DBG: %d symbols%s. s n c q b r i x: type help-less commands, see neptune/dbg.c\n", nsym, hw_ok ? ", UBC" : "");
    bp_used[0] = 1;
    bp_addr[0] = a;
    plant_user(0xFFFFFFFFUL);
    started = 1;
    return user_main(argc, argv);
}
