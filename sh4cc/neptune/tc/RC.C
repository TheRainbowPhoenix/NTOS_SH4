/* RC.C: the Neptune resource compiler.  rc name[.rc] [-o out.c]
 *
 * Reads a Windows-style resource script and writes a C file with the resources as constant tables:
 * menus, dialogs, string tables and icons.  Compile that file with SH4CC, link it with the program,
 * and call rc_init() once from WinMain; LoadMenu, LoadString, DialogBox and LoadIcon then find them.
 *
 *   #define IDM_OPEN 100                      (numbers and #include "x.h" files with #defines)
 *   STRINGTABLE BEGIN IDS_HELLO "Hello" END
 *   IDR_MAIN MENU BEGIN
 *       POPUP "&File" BEGIN MENUITEM "&Open", IDM_OPEN  MENUITEM SEPARATOR  MENUITEM "E&xit", IDM_EXIT END
 *   END
 *   IDD_ABOUT DIALOG 0, 0, 200, 80 CAPTION "About" HEIGHT 35 ALIGN CENTER BEGIN
 *       LTEXT "Neptune", -1, 8, 8, 120, 16     PUSHBUTTON "OK", IDOK, 70, 50, 60, 22
 *   END
 *   IDI_APP ICON "app.ico"                      (16x16 or 32x32, 1, 4 or 8 bits per pixel)
 *
 * HEIGHT is a percentage of the screen (25, 35, 55, 60, 75, 95) and ALIGN is TOP, CENTER or BOTTOM,
 * like the original GUIDialog.  Plain C, so it builds with SH4CC on the calculator too. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <ctype.h>

#define MAXTOK 128
#define MAXDEF 400
#define MAXOUT 600

static char defname[MAXDEF][32];
static long defval[MAXDEF];
static int ndef;
static char *src;
static int pos, line = 1;
static char srcname[80];
static FILE *out;
static int tok;               /* 'i' identifier, 'n' number, 's' string, 0 end of file, otherwise the character */
static char text[MAXTOK];
static long num;
static int errors;
static int uid;

static void fail(char *msg)
{
    fprintf(stderr, "%s(%d): error: %s\n", srcname, line, msg);
    errors++;
}

static void define(char *name, long v)
{
    int i;
    for (i = 0; i < ndef; i++)
        if (!strcmp(defname[i], name)) { defval[i] = v; return; }
    if (ndef < MAXDEF) {
        strncpy(defname[ndef], name, 31);
        defname[ndef][31] = 0;
        defval[ndef++] = v;
    }
}
static int lookup(char *name, long *v)
{
    int i;
    for (i = 0; i < ndef; i++)
        if (!strcmp(defname[i], name)) { *v = defval[i]; return 1; }
    return 0;
}

static char *slurp(char *name)
{
    FILE *f = fopen(name, "rb");
    long n;
    char *b;
    if (!f) return 0;
    fseek(f, 0, SEEK_END);
    n = ftell(f);
    fseek(f, 0, SEEK_SET);
    b = (char *)malloc(n + 2);
    if (!b) { fclose(f); return 0; }
    n = (long)fread(b, 1, n, f);
    b[n] = 0;
    fclose(f);
    return b;
}

/* ---- header files: only #define NAME number matters (an enum is not read) ---- */
static void read_header(char *name)
{
    char *b = slurp(name), *p, nm[40];
    long v;
    int k;
    if (!b) { fail("cannot open include file"); return; }
    for (p = b; *p; ) {
        while (*p == ' ' || *p == '\t') p++;
        if (p[0] == '#') {
            p++;
            while (*p == ' ') p++;
            if (!strncmp(p, "define", 6) && (p[6] == ' ' || p[6] == '\t')) {
                p += 6;
                while (*p == ' ' || *p == '\t') p++;
                k = 0;
                while ((isalnum((unsigned char)*p) || *p == '_') && k < 39) nm[k++] = *p++;
                nm[k] = 0;
                while (*p == ' ' || *p == '\t' || *p == '(') p++;
                if (isdigit((unsigned char)*p) || *p == '-') {
                    v = strtol(p, 0, 0);
                    define(nm, v);
                } else if (isalpha((unsigned char)*p) || *p == '_') {
                    char other[40];
                    k = 0;
                    while ((isalnum((unsigned char)*p) || *p == '_') && k < 39) other[k++] = *p++;
                    other[k] = 0;
                    if (lookup(other, &v)) define(nm, v);
                }
            }
        }
        while (*p && *p != '\n') p++;
        if (*p) p++;
    }
    free(b);
}

/* ---- the scanner ---- */
static void next(void)
{
    int k;
    for (;;) {
        while (src[pos] == ' ' || src[pos] == '\t' || src[pos] == '\r' || src[pos] == '\n') {
            if (src[pos] == '\n') line++;
            pos++;
        }
        if (src[pos] == '/' && src[pos + 1] == '/') { while (src[pos] && src[pos] != '\n') pos++; continue; }
        if (src[pos] == '/' && src[pos + 1] == '*') {
            pos += 2;
            while (src[pos] && !(src[pos] == '*' && src[pos + 1] == '/')) { if (src[pos] == '\n') line++; pos++; }
            if (src[pos]) pos += 2;
            continue;
        }
        if (src[pos] == '#') {                    /* #define / #include / anything else is skipped */
            char word[16];
            pos++;
            k = 0;
            while (isalpha((unsigned char)src[pos]) && k < 15) word[k++] = src[pos++];
            word[k] = 0;
            while (src[pos] == ' ' || src[pos] == '\t') pos++;
            if (!strcmp(word, "include") && (src[pos] == '"' || src[pos] == '<')) {
                char name[80], close = src[pos] == '"' ? '"' : '>';
                pos++;
                k = 0;
                while (src[pos] && src[pos] != close && src[pos] != '\n' && k < 79) name[k++] = src[pos++];
                name[k] = 0;
                if (!strcmp(name, "windows.h") || !strcmp(name, "winconst.h")) { }
                else read_header(name);
            } else if (!strcmp(word, "define")) {
                char nm[40];
                long v;
                k = 0;
                while ((isalnum((unsigned char)src[pos]) || src[pos] == '_') && k < 39) nm[k++] = src[pos++];
                nm[k] = 0;
                while (src[pos] == ' ' || src[pos] == '\t' || src[pos] == '(') pos++;
                if (isdigit((unsigned char)src[pos]) || src[pos] == '-') define(nm, strtol(src + pos, 0, 0));
                else if (isalpha((unsigned char)src[pos]) || src[pos] == '_') {
                    char other[40];
                    k = 0;
                    while ((isalnum((unsigned char)src[pos]) || src[pos] == '_') && k < 39) other[k++] = src[pos++];
                    other[k] = 0;
                    if (lookup(other, &v)) define(nm, v);
                }
            }
            while (src[pos] && src[pos] != '\n') pos++;
            continue;
        }
        break;
    }
    if (!src[pos]) { tok = 0; return; }
    if (isalpha((unsigned char)src[pos]) || src[pos] == '_') {
        k = 0;
        while ((isalnum((unsigned char)src[pos]) || src[pos] == '_') && k < MAXTOK - 1) text[k++] = src[pos++];
        text[k] = 0;
        tok = 'i';
        return;
    }
    if (isdigit((unsigned char)src[pos]) || (src[pos] == '-' && isdigit((unsigned char)src[pos + 1]))) {
        char *e;
        num = strtol(src + pos, &e, 0);
        pos = (int)(e - src);
        tok = 'n';
        return;
    }
    if (src[pos] == '"') {
        k = 0;
        pos++;
        while (src[pos] && src[pos] != '"' && src[pos] != '\n') {
            char c = src[pos++];
            if (c == '\\') {
                c = src[pos++];
                if (c == 'n') c = '\n';
                else if (c == 't') c = '\t';
                else if (c == '0') c = 0;
            }
            if (c == '"' ) { }
            if (k < MAXTOK - 1) text[k++] = c;
        }
        if (src[pos] == '"') {
            pos++;
            if (src[pos] == '"') { text[k++] = '"'; pos++; }          /* "" inside a string, as in real RC */
        }
        text[k] = 0;
        tok = 's';
        return;
    }
    tok = src[pos++];
}
static int is_word(char *w) { return tok == 'i' && !strcmp(text, w); }
static int is_begin(void) { return is_word("BEGIN") || tok == '{'; }
static int is_end(void) { return is_word("END") || tok == '}'; }

/* the value of an id: a number, a defined name, or a -1 */
static long value(void)
{
    long v = 0;
    if (tok == 'n') v = num;
    else if (tok == 'i') {
        if (!lookup(text, &v)) {
            char msg[160];
            sprintf(msg, "undefined name %s", text);
            fail(msg);
        }
    } else fail("a number or a name was expected");
    next();
    return v;
}
static void skip_comma(void) { if (tok == ',') next(); }

static void cstring(char *s)
{
    putc('"', out);
    for (; *s; s++) {
        unsigned char c = (unsigned char)*s;
        if (c == '"' || c == '\\') fprintf(out, "\\%c", c);
        else if (c == '\n') fputs("\\n", out);
        else if (c == '\t') fputs("\\t", out);
        else if (c < 32 || c > 126) fprintf(out, "\\%03o", c);
        else putc(c, out);
    }
    putc('"', out);
}

/* ---- what the output remembers for the table at the end ---- */
static int rtype[MAXOUT], rid[MAXOUT], rn[MAXOUT];
static char rsym[MAXOUT][24];
static int nres;
static void add_res(int type, int id, char *sym, int n)
{
    if (nres >= MAXOUT) { fail("too many resources"); return; }
    rtype[nres] = type; rid[nres] = id; rn[nres] = n;
    strncpy(rsym[nres], sym, 23);
    rsym[nres][23] = 0;
    nres++;
}

/* ---- STRINGTABLE ---- */
static void do_stringtable(void)
{
    next();
    while (!is_begin() && tok) next();                 /* options */
    next();
    while (tok && !is_end()) {
        long id = value();
        char sym[24];
        skip_comma();
        if (tok != 's') { fail("a string was expected"); break; }
        sprintf(sym, "rs_%d", uid++);
        fprintf(out, "static const char %s[] = ", sym);
        cstring(text);
        fputs(";\n", out);
        add_res(3, (int)id, sym, 0);
        next();
    }
    next();
}

/* ---- MENU ---- */
static void menu_items(char *arrname, int *count)
{
    /* collect the items at this level in memory, writing nested arrays first */
    char tx[64][40];
    int kind[64], id[64], flags[64], n = 0, i;
    char sub[64][24];
    /* tokens: after BEGIN */
    while (tok && !is_end() && n < 64) {
        if (is_word("POPUP")) {
            int sn;
            char nm[24];
            next();
            strncpy(tx[n], text, 39); tx[n][39] = 0;
            next();
            while (!is_begin() && tok) next();
            next();
            sprintf(nm, "rm_%d", uid++);
            menu_items(nm, &sn);
            kind[n] = 1; id[n] = sn; flags[n] = 0;
            strcpy(sub[n], nm);
            n++;
        } else if (is_word("MENUITEM")) {
            next();
            if (is_word("SEPARATOR")) { kind[n] = 2; id[n] = 0; tx[n][0] = 0; sub[n][0] = 0; flags[n] = 0; n++; next(); }
            else {
                strncpy(tx[n], text, 39); tx[n][39] = 0;
                next();
                skip_comma();
                id[n] = (int)value();
                flags[n] = 0;
                while (tok == ',' || tok == 'i') {          /* GRAYED, CHECKED, ... */
                    if (tok == ',') { next(); continue; }
                    if (!strcmp(text, "GRAYED") || !strcmp(text, "INACTIVE")) flags[n] |= 1;
                    else if (!strcmp(text, "CHECKED")) flags[n] |= 2;
                    else break;
                    next();
                }
                kind[n] = 0; sub[n][0] = 0;
                n++;
            }
        } else { fail("MENUITEM or POPUP was expected"); next(); }
    }
    next();                                            /* END */
    fprintf(out, "static const MENUITEMRES %s[] = {\n", arrname);
    for (i = 0; i < n; i++) {
        fprintf(out, "    { %d, %d, %d, ", kind[i], id[i], flags[i]);
        cstring(tx[i]);
        if (kind[i] == 1) fprintf(out, ", %s },\n", sub[i]);
        else fputs(", 0 },\n", out);
    }
    fputs("    { -1, 0, 0, 0, 0 }\n};\n", out);
    *count = n;
}
static void do_menu(int id)
{
    char sym[24];
    int n;
    next();
    while (!is_begin() && tok) next();
    next();
    sprintf(sym, "rm_%d", uid++);
    menu_items(sym, &n);
    add_res(1, id, sym, n);
}

/* ---- DIALOG ---- */
typedef struct { char cls[10]; char text[40]; int id, x, y, cx, cy; long style; } Ctl;
static void do_dialog(int id)
{
    static Ctl ctl[48];
    char caption[48], sym[24], csym[24];
    int x, y, cx, cy, height = 55, align = 1, n = 0, i;
    caption[0] = 0;
    next();
    x = (int)value(); skip_comma(); y = (int)value(); skip_comma(); cx = (int)value(); skip_comma(); cy = (int)value();
    while (tok && !is_begin()) {
        if (is_word("CAPTION")) { next(); strncpy(caption, text, 47); caption[47] = 0; next(); }
        else if (is_word("HEIGHT")) { next(); height = (int)value(); }
        else if (is_word("ALIGN")) {
            next();
            if (is_word("TOP")) align = 0; else if (is_word("BOTTOM")) align = 2; else align = 1;
            next();
        } else next();
    }
    next();
    while (tok && !is_end() && n < 48) {
        Ctl *c = &ctl[n];
        long st = 0;
        memset(c, 0, sizeof *c);
        if (is_word("PUSHBUTTON") || is_word("DEFPUSHBUTTON") || is_word("CHECKBOX") || is_word("AUTOCHECKBOX") ||
            is_word("RADIOBUTTON") || is_word("GROUPBOX")) {
            strcpy(c->cls, "BUTTON");
            st = is_word("DEFPUSHBUTTON") ? 1 : is_word("CHECKBOX") || is_word("AUTOCHECKBOX") ? 3 : is_word("RADIOBUTTON") ? 9 : is_word("GROUPBOX") ? 7 : 0;
            next();
            strncpy(c->text, text, 39); next(); skip_comma();
        } else if (is_word("LTEXT") || is_word("CTEXT") || is_word("RTEXT")) {
            strcpy(c->cls, "STATIC");
            st = is_word("CTEXT") ? 1 : is_word("RTEXT") ? 2 : 0;
            next();
            strncpy(c->text, text, 39); next(); skip_comma();
        } else if (is_word("EDITTEXT")) {
            strcpy(c->cls, "EDIT");
            next();
        } else { fail("unknown dialog control"); next(); continue; }
        c->id = (int)value(); skip_comma();
        c->x = (int)value(); skip_comma(); c->y = (int)value(); skip_comma();
        c->cx = (int)value(); skip_comma(); c->cy = (int)value();
        c->style = st;
        while (tok == ',') { next(); if (tok == 'i' || tok == 'n') next(); }       /* trailing style words are ignored */
        n++;
    }
    next();
    sprintf(csym, "rc_%d", uid++);
    fprintf(out, "static const DLGCTLRES %s[] = {\n", csym);
    for (i = 0; i < n; i++) {
        fprintf(out, "    { \"%s\", ", ctl[i].cls);
        cstring(ctl[i].text);
        fprintf(out, ", %d, %d, %d, %d, %d, %ld },\n", ctl[i].id, ctl[i].x, ctl[i].y, ctl[i].cx, ctl[i].cy, ctl[i].style);
    }
    fputs("    { 0, 0, 0, 0, 0, 0, 0, 0 }\n};\n", out);
    sprintf(sym, "rd_%d", uid++);
    fprintf(out, "static const DLGRES %s = { ", sym);
    cstring(caption);
    fprintf(out, ", %d, %d, %d, %d, %d, %d, %d, %s };\n", x, y, cx, cy, height, align, n, csym);
    add_res(2, id, sym, 0);
    /* the table wants the address of the DLGRES */
    rn[nres - 1] = -1;
}

/* ---- ICON: a .ico file with a 16x16 or 32x32 image, converted to RGB565 (0xF81F is transparent) ---- */
static unsigned le16(unsigned char *p) { return p[0] | p[1] << 8; }
static unsigned long le32(unsigned char *p) { return p[0] | (unsigned long)p[1] << 8 | (unsigned long)p[2] << 16 | (unsigned long)p[3] << 24; }
static void do_icon(int id)
{
    unsigned char *b;
    FILE *f;
    long size;
    char sym[24];
    int n, i, best = -1, w, h, bpp, x, y, ncol;
    unsigned long off, hdr;
    unsigned char *img, *pal, *xor, *and;
    unsigned short colors[256];
    long rowx, rowa;
    next();
    f = fopen(text, "rb");
    if (!f) { fail("cannot open the icon file"); next(); return; }
    fseek(f, 0, SEEK_END); size = ftell(f); fseek(f, 0, SEEK_SET);
    b = (unsigned char *)malloc(size + 4);
    size = (long)fread(b, 1, size, f);
    fclose(f);
    next();
    if (size < 22 || le16(b + 2) != 1) { fail("not an .ico file"); free(b); return; }
    n = (int)le16(b + 4);
    for (i = 0; i < n; i++) {
        int iw = b[6 + i * 16] ? b[6 + i * 16] : 256;
        if (iw <= 32 && (best < 0 || iw > (b[6 + best * 16] ? b[6 + best * 16] : 256))) best = i;
    }
    if (best < 0) { fail("the icon has no image up to 32x32"); free(b); return; }
    off = le32(b + 6 + best * 16 + 12);
    img = b + off;
    hdr = le32(img);
    w = (int)le32(img + 4);
    h = (int)le32(img + 8) / 2;
    bpp = (int)le16(img + 14);
    ncol = bpp <= 8 ? (int)le32(img + 32) : 0;
    if (bpp <= 8 && ncol == 0) ncol = 1 << bpp;
    if (bpp != 1 && bpp != 4 && bpp != 8) { fail("the icon must be 1, 4 or 8 bits per pixel"); free(b); return; }
    pal = img + hdr;
    for (i = 0; i < ncol && i < 256; i++)
        colors[i] = (unsigned short)(((pal[i * 4 + 2] >> 3) << 11) | ((pal[i * 4 + 1] >> 2) << 5) | (pal[i * 4] >> 3));
    xor = pal + ncol * 4;
    rowx = ((w * bpp + 31) / 32) * 4;
    rowa = ((w + 31) / 32) * 4;
    and = xor + rowx * h;
    sprintf(sym, "ri_%d", uid++);
    fprintf(out, "static const unsigned short %s[%d] = {", sym, w * h);
    for (y = 0; y < h; y++) {
        for (x = 0; x < w; x++) {
            unsigned char *row = xor + (long)(h - 1 - y) * rowx;
            int idx = bpp == 8 ? row[x] : bpp == 4 ? ((x & 1) ? row[x / 2] & 15 : row[x / 2] >> 4) : (row[x / 8] >> (7 - (x & 7))) & 1;
            int clear = (and[(long)(h - 1 - y) * rowa + x / 8] >> (7 - (x & 7))) & 1;
            if ((x + y * w) % 12 == 0) fputs("\n   ", out);
            fprintf(out, " 0x%04X,", clear ? 0xF81F : colors[idx]);
        }
    }
    fputs("\n};\n", out);
    fprintf(out, "static const ICONRES %s_i = { %d, %d, %s };\n", sym, w, h, sym);
    strcat(sym, "_i");
    add_res(4, id, sym, -1);
    free(b);
}

/* ---- BITMAP: a 4 or 8 bit .bmp strip of square cells (cell size = the height), stored cell after cell as RGB565;
 * light grey (192,192,192) is the transparent colour of a toolbar strip (0xF81F) ---- */
static void do_bitmap(int id)
{
    unsigned char *b;
    FILE *f;
    long size, off;
    char sym[24];
    int w, h, bpp, ncol, i, c, x, y, cell, n;
    unsigned short colors[256];
    unsigned char *pal;
    long row;
    next();
    f = fopen(text, "rb");
    if (!f) { fail("cannot open the bitmap file"); next(); return; }
    fseek(f, 0, SEEK_END); size = ftell(f); fseek(f, 0, SEEK_SET);
    b = (unsigned char *)malloc(size + 4);
    size = (long)fread(b, 1, size, f);
    fclose(f);
    next();
    if (size < 54 || b[0] != 'B' || b[1] != 'M') { fail("not a .bmp file"); free(b); return; }
    off = (long)le32(b + 10);
    w = (int)le32(b + 18);
    h = (int)le32(b + 22);
    bpp = (int)le16(b + 28);
    ncol = (int)le32(b + 46);
    if (bpp != 4 && bpp != 8) { fail("the bitmap must be 4 or 8 bits per pixel"); free(b); return; }
    if (ncol == 0) ncol = 1 << bpp;
    pal = b + 14 + (long)le32(b + 14);
    for (i = 0; i < ncol && i < 256; i++) {
        int r = pal[i * 4 + 2], g = pal[i * 4 + 1], bl = pal[i * 4];
        colors[i] = (r == 192 && g == 192 && bl == 192) ? 0xF81F : (unsigned short)(((r >> 3) << 11) | ((g >> 2) << 5) | (bl >> 3));
    }
    cell = h;
    n = w / cell;
    row = ((w * bpp + 31) / 32) * 4;
    sprintf(sym, "rb_%d", uid++);
    fprintf(out, "static const unsigned short %s[%d] = {", sym, n * cell * cell);
    for (c = 0; c < n; c++)
        for (y = 0; y < cell; y++)
            for (x = 0; x < cell; x++) {
                unsigned char *r = b + off + (long)(h - 1 - y) * row;
                int px = c * cell + x;
                int idx = bpp == 8 ? r[px] : ((px & 1) ? r[px / 2] & 15 : r[px / 2] >> 4);
                if ((x + y * cell) % 12 == 0) fputs("\n   ", out);
                fprintf(out, " 0x%04X,", colors[idx]);
            }
    fputs("\n};\n", out);
    fprintf(out, "static const BITMAPRES %s_i = { %d, %d, %s };\n", sym, cell, n, sym);
    strcat(sym, "_i");
    add_res(5, id, sym, -1);
    free(b);
}

static int compile(char *name)
{
    char *p;
    long id;
    char *base = name;
    (void)base;
    src = slurp(name);
    if (!src) { fprintf(stderr, "rc: cannot open %s\n", name); return 1; }
    strncpy(srcname, name, 79);
    pos = 0; line = 1;
    next();
    while (tok && !errors) {
        if (is_word("STRINGTABLE")) { do_stringtable(); continue; }
        if (tok == 'i' || tok == 'n') {
            id = 0;
            if (tok == 'n') id = num;
            else if (!lookup(text, &id)) { char m[160]; sprintf(m, "undefined name %s", text); fail(m); break; }
            next();
            if (is_word("MENU")) { do_menu((int)id); continue; }
            if (is_word("DIALOG")) { do_dialog((int)id); continue; }
            if (is_word("ICON")) { do_icon((int)id); continue; }
            if (is_word("BITMAP")) { do_bitmap((int)id); continue; }
            fail("MENU, DIALOG, ICON or BITMAP was expected");
            break;
        }
        fail("unexpected character");
        break;
    }
    p = src;
    (void)p;
    return errors != 0;
}

int main(int argc, char **argv)
{
    char in[80], oname[80];
    char *dot;
    int i, bad;
    in[0] = oname[0] = 0;
    for (i = 1; i < argc; i++) {
        if (!strcmp(argv[i], "-E") && i + 1 < argc) { freopen(argv[i + 1], "w", stderr); i++; }
        else if (!strcmp(argv[i], "-o") && i + 1 < argc) {
            if (strlen(argv[i + 1]) > 70) { fprintf(stderr, "rc: output name too long\n"); return 2; }
            strcpy(oname, argv[++i]);
        } else {
            if (strlen(argv[i]) > 70) { fprintf(stderr, "rc: input name too long\n"); return 2; }
            strcpy(in, argv[i]);
        }
    }
    if (!in[0]) { printf("usage: rc name[.rc] [-o out.c]\n"); return 2; }
    dot = strrchr(in, '.');
    if (!dot || strchr(dot, '\\') || strchr(dot, '/')) strcat(in, ".rc");
    if (!oname[0]) {
        strcpy(oname, in);
        dot = strrchr(oname, '.');
        strcpy(dot, "RC.c");
    }
    out = fopen(oname, "w");
    if (!out) { fprintf(stderr, "rc: cannot create %s\n", oname); return 1; }
    fputs("/* generated by RC; do not edit */\n#include <windows.h>\n", out);
    bad = compile(in);
    fputs("static const RESENTRY rc_table[] = {\n", out);
    for (i = 0; i < nres; i++) {
        if (rn[i] == -1 || rtype[i] == 2) fprintf(out, "    { %d, %d, &%s, 0 },\n", rtype[i], rid[i], rsym[i]);
        else if (rtype[i] == 4) fprintf(out, "    { %d, %d, &%s, 0 },\n", rtype[i], rid[i], rsym[i]);
        else fprintf(out, "    { %d, %d, %s, %d },\n", rtype[i], rid[i], rsym[i], rn[i]);
    }
    fprintf(out, "    { 0, 0, 0, 0 }\n};\nvoid rc_init(void) { RegisterResources(rc_table); }\n");
    fclose(out);
    if (bad) { remove(oname); return 1; }
    printf("%s: %d resources\n", oname, nres);
    return 0;
}
