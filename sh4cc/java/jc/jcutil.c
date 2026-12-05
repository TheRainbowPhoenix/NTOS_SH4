/* jcutil.c: arena, diagnostics, the lexer */
#include "jc.h"
#include <stdarg.h>
#include <ctype.h>

#define CHUNK 32768
static char *chunk;
static int chunk_left;
void *jc_alloc(int n)
{
    void *p;
    n = (n + 3) & ~3;
    if (n > CHUNK / 2) { p = calloc(1, n); if (!p) { fprintf(jc_err, "sh4jc: out of memory\n"); exit(4); } return p; }
    if (n > chunk_left) {
        chunk = (char *)calloc(1, CHUNK);
        if (!chunk) { fprintf(jc_err, "sh4jc: out of memory\n"); exit(4); }
        chunk_left = CHUNK;
    }
    p = chunk;
    chunk += n;
    chunk_left -= n;
    return p;
}
char *jc_strndup(const char *s, int n)
{
    char *p = (char *)jc_alloc(n + 1);
    memcpy(p, s, n);
    p[n] = 0;
    return p;
}
char *jc_strdup(const char *s) { return jc_strndup(s, (int)strlen(s)); }
char *jc_fmt(const char *fmt, ...)
{
    char buf[1024];
    va_list ap;
    va_start(ap, fmt);
    vsnprintf(buf, sizeof buf, fmt, ap);
    va_end(ap);
    return jc_strdup(buf);
}
const char *jc_file = "";
int jc_bail;
jmp_buf jc_jmp;
jmp_buf *jc_stmt_jmp;
FILE *jc_errfp;
int jc_jmp_armed;
static int nerrors;
int jc_errors(void) { return nerrors; }
static void report(int line, const char *fmt, va_list ap)
{
    char buf[1024];
    vsnprintf(buf, sizeof buf, fmt, ap);
    fflush(stdout);
    if (line > 0) fprintf(jc_err, "%s%s:%d: error: %s\n", jc_errfp ? "sh4jc: " : "", jc_file, line, buf);
    else fprintf(jc_err, "%s%s: error: %s\n", jc_errfp ? "sh4jc: " : "", jc_file, buf);
    nerrors++;
}
void jc_error(int line, const char *fmt, ...)
{
    va_list ap;
    va_start(ap, fmt);
    report(line, fmt, ap);
    va_end(ap);
    if (nerrors > 40) { fprintf(jc_err, "sh4jc: too many errors\n"); exit(1); }
    if (jc_stmt_jmp) longjmp(*jc_stmt_jmp, 1);
}
void jc_fatal(int line, const char *fmt, ...)
{
    va_list ap;
    va_start(ap, fmt);
    report(line, fmt, ap);
    va_end(ap);
    jc_bail = 1;
    if (jc_jmp_armed) longjmp(jc_jmp, 1);
}

/* ---------------------------------------------------------------- lexer */
static const char *kwnames[] = {
    "abstract", "assert", "boolean", "break", "byte", "case", "catch", "char", "class", "const", "continue",
    "default", "do", "double", "else", "enum", "extends", "final", "finally", "float", "for", "goto", "if",
    "implements", "import", "instanceof", "int", "interface", "long", "native", "new", "package", "private",
    "protected", "public", "return", "short", "static", "strictfp", "super", "switch", "synchronized", "this",
    "throw", "throws", "transient", "try", "void", "volatile", "while", "true", "false", "null", 0
};
static int keyword(const char *s, int n)
{
    int i;
    for (i = 0; kwnames[i]; i++)
        if ((int)strlen(kwnames[i]) == n && memcmp(kwnames[i], s, n) == 0) return KW_ABSTRACT + i;
    return 0;
}
typedef struct Lex { const char *s; int len, p, line; Tok *t; int n, cap; } Lex;
static void put(Lex *x, int kind, int line, int pos, char *text, int v0, int v1, int flag)
{
    Tok *t;
    if (x->n >= x->cap) {
        x->cap = x->cap ? x->cap * 2 : 1024;
        x->t = (Tok *)realloc(x->t, x->cap * sizeof(Tok));
        if (!x->t) { fprintf(jc_err, "sh4jc: out of memory\n"); exit(4); }
    }
    t = &x->t[x->n++];
    t->kind = (short)kind; t->flag = (short)flag; t->line = line; t->pos = pos; t->text = text; t->v0 = v0; t->v1 = v1;
}
static int hexval(int c) { return c >= '0' && c <= '9' ? c - '0' : c >= 'a' && c <= 'f' ? c - 'a' + 10 : c >= 'A' && c <= 'F' ? c - 'A' + 10 : -1; }
static void utf8_put(char *buf, int *n, unsigned c)
{
    if (c < 0x80) buf[(*n)++] = (char)c;
    else if (c < 0x800) { buf[(*n)++] = (char)(0xC0 | (c >> 6)); buf[(*n)++] = (char)(0x80 | (c & 63)); }
    else { buf[(*n)++] = (char)(0xE0 | (c >> 12)); buf[(*n)++] = (char)(0x80 | ((c >> 6) & 63)); buf[(*n)++] = (char)(0x80 | (c & 63)); }
}
/* one escape sequence after the backslash; returns the character value, -1 on error */
static int escape(Lex *x)
{
    int c = (unsigned char)x->s[x->p++], v, i;
    switch (c) {
    case 'n': return '\n'; case 't': return '\t'; case 'r': return '\r'; case 'b': return '\b'; case 'f': return '\f';
    case 's': return ' '; case '0': case '1': case '2': case '3': case '4': case '5': case '6': case '7':
        v = c - '0';
        for (i = 0; i < 2 && x->p < x->len && x->s[x->p] >= '0' && x->s[x->p] <= '7' && (v * 8 + x->s[x->p] - '0') <= 255; i++) v = v * 8 + x->s[x->p++] - '0';
        return v;
    case '\\': return '\\'; case '\'': return '\''; case '"': return '"';
    case 'u':
        while (x->p < x->len && x->s[x->p] == 'u') x->p++;
        v = 0;
        for (i = 0; i < 4; i++) { int h = x->p < x->len ? hexval(x->s[x->p]) : -1; if (h < 0) return -1; v = v * 16 + h; x->p++; }
        return v;
    }
    return -1;
}
/* decode one UTF-8 character of source text */
static unsigned decode(Lex *x)
{
    unsigned c = (unsigned char)x->s[x->p++];
    if (c >= 0xE0 && x->p + 1 < x->len + 0) { c = ((c & 15) << 12) | (((unsigned char)x->s[x->p] & 63) << 6) | ((unsigned char)x->s[x->p + 1] & 63); x->p += 2; }
    else if (c >= 0xC0 && x->p < x->len) { c = ((c & 31) << 6) | ((unsigned char)x->s[x->p] & 63); x->p++; }
    return c;
}
static int lex_string(Lex *x, int line)
{
    char *buf = (char *)malloc(x->len - x->p + 8);
    int n = 0, start = x->p - 1;
    if (!buf) return 0;
    for (;;) {
        int c;
        if (x->p >= x->len || x->s[x->p] == '\n') { free(buf); jc_error(line, "unterminated string literal"); return 0; }
        c = (unsigned char)x->s[x->p];
        if (c == '"') { x->p++; break; }
        if (c == '\\') {
            int v;
            x->p++;
            v = escape(x);
            if (v < 0) { free(buf); jc_error(line, "illegal escape character"); return 0; }
            utf8_put(buf, &n, (unsigned)v);
        } else buf[n++] = (char)(unsigned char)x->s[x->p++];
    }
    buf[n] = 0;
    put(x, TK_STRING, line, start, jc_strndup(buf, n), n, 0, 0);
    free(buf);
    return 1;
}
static int lex_number(Lex *x, int line)
{
    int start = x->p, radix = 10, isfloat = 0, flag = 0, i;
    char tmp[80];
    int n = 0;
    const char *s = x->s;
    if (s[x->p] == '0' && x->p + 1 < x->len && (s[x->p + 1] == 'x' || s[x->p + 1] == 'X')) { radix = 16; x->p += 2; flag = 1; }
    else if (s[x->p] == '0' && x->p + 1 < x->len && (s[x->p + 1] == 'b' || s[x->p + 1] == 'B')) { radix = 2; x->p += 2; flag = 1; }
    for (;;) {
        int c = x->p < x->len ? (unsigned char)s[x->p] : 0;
        if (c == '_') { x->p++; continue; }
        if (radix == 16 ? hexval(c) >= 0 : (c >= '0' && c <= '9')) { if (n < 70) tmp[n++] = (char)c; x->p++; continue; }
        if (radix == 10 && c == '.' && x->p + 1 < x->len && s[x->p + 1] >= '0' && s[x->p + 1] <= '9') { isfloat = 1; if (n < 70) tmp[n++] = '.'; x->p++; continue; }
        if (radix == 10 && c == '.' && !isfloat && !(x->p + 1 < x->len && (isalpha((unsigned char)s[x->p + 1]) || s[x->p + 1] == '.'))) { isfloat = 1; if (n < 70) tmp[n++] = '.'; x->p++; continue; }
        if (radix == 10 && (c == 'e' || c == 'E')) {
            isfloat = 1;
            if (n < 70) tmp[n++] = 'e';
            x->p++;
            if (x->p < x->len && (s[x->p] == '+' || s[x->p] == '-')) { if (n < 70) tmp[n++] = s[x->p]; x->p++; }
            continue;
        }
        break;
    }
    tmp[n] = 0;
    if (radix == 10 && !isfloat && n > 1 && tmp[0] == '0') { radix = 8; flag = 1; }
    {
        int c = x->p < x->len ? s[x->p] : 0;
        if (radix == 10 && (c == 'f' || c == 'F' || c == 'd' || c == 'D' || isfloat)) {
            int kind = TK_DOUBLE;
            int dv[2];
            if (c == 'f' || c == 'F') { kind = TK_FLOAT; x->p++; } else if (c == 'd' || c == 'D') x->p++;
            if (!parse_double(tmp, dv)) { jc_error(line, "malformed floating-point literal"); return 0; }
            if (kind == TK_FLOAT) { int fb = d_tofloat(dv); put(x, TK_FLOAT, line, start, jc_strdup(tmp), fb, 0, 0); }
            else put(x, TK_DOUBLE, line, start, jc_strdup(tmp), dv[0], dv[1], 0);
            return 1;
        }
        if (c == 'f' || c == 'F' || c == 'd' || c == 'D') {                  /* 1f on a radix-10 integer text handled above; hex f is a digit */
        }
        {
            unsigned vh = 0, vl = 0;
            int islong = 0, overflow = 0;
            if (c == 'l' || c == 'L') { islong = 1; x->p++; }
            if (n == 0) { jc_error(line, "malformed number"); return 0; }
            for (i = 0; i < n; i++) {
                int d = hexval(tmp[i]);
                unsigned l0, l1, h0, h1, carry, t;
                if (d < 0 || d >= radix) { jc_error(line, "illegal digit in number"); return 0; }
                /* (vh:vl) = (vh:vl) * radix + d, detecting a carry out of bit 63; 16-bit pieces keep it in 32-bit arithmetic */
                l0 = (vl & 0xffff) * (unsigned)radix + (unsigned)d;
                l1 = (vl >> 16) * (unsigned)radix + (l0 >> 16);
                h0 = (vh & 0xffff) * (unsigned)radix + (l1 >> 16);
                h1 = (vh >> 16) * (unsigned)radix + (h0 >> 16);
                carry = h1 >> 16;
                if (carry) overflow = 1;
                t = h1 & 0xffff;
                vl = (l0 & 0xffff) | ((l1 & 0xffff) << 16);
                vh = (h0 & 0xffff) | (t << 16);
            }
            if (!islong) {
                if (vh != 0 || (radix == 10 ? vl > 0x80000000u : 0)) overflow = 1;
                if (overflow) { jc_error(line, "integer number too large: %s", tmp); return 0; }
                put(x, TK_INT, line, start, jc_strdup(tmp), (int)vl, 0, flag);
            } else {
                if (radix == 10 && (vh > 0x80000000u || (vh == 0x80000000u && vl != 0))) overflow = 1;
                if (overflow) { jc_error(line, "long number too large: %s", tmp); return 0; }
                put(x, TK_LONG, line, start, jc_strdup(tmp), (int)vh, (int)vl, flag);
            }
            return 1;
        }
    }
}
static const char *ops3[] = { "<<=", "...", 0 };
static const char *ops2[] = { "==", "!=", "<=", ">=", "&&", "||", "++", "--", "<<", "+=", "-=", "*=", "/=", "%=", "&=", "|=", "^=", "->", "::", 0 };
static const int ops2k[] = { TK_EQ, TK_NE, TK_LE, TK_GE, TK_ANDAND, TK_OROR, TK_INC, TK_DEC, TK_SHL, TK_ADDEQ, TK_SUBEQ, TK_MULEQ, TK_DIVEQ, TK_MODEQ, TK_ANDEQ, TK_OREQ, TK_XOREQ, TK_ARROW, TK_COLCOL };
Tok *jc_lex(const char *src, int len, int *ntok)
{
    Lex x;
    int errs0 = jc_errors();
    memset(&x, 0, sizeof x);
    x.s = src; x.len = len; x.line = 1;
    while (x.p < len) {
        int c = (unsigned char)src[x.p], line = x.line, start = x.p;
        if (c == '\n') { x.line++; x.p++; continue; }
        if (c == ' ' || c == '\t' || c == '\r' || c == '\f') { x.p++; continue; }
        if (c == '/' && x.p + 1 < len && src[x.p + 1] == '/') { while (x.p < len && src[x.p] != '\n') x.p++; continue; }
        if (c == '/' && x.p + 1 < len && src[x.p + 1] == '*') {
            x.p += 2;
            while (x.p + 1 < len && !(src[x.p] == '*' && src[x.p + 1] == '/')) { if (src[x.p] == '\n') x.line++; x.p++; }
            if (x.p + 1 >= len) { jc_error(line, "unterminated comment"); break; }
            x.p += 2;
            continue;
        }
        if (isalpha(c) || c == '_' || c == '$' || c >= 0x80) {
            int kw;
            while (x.p < len && (isalnum((unsigned char)src[x.p]) || src[x.p] == '_' || src[x.p] == '$' || (unsigned char)src[x.p] >= 0x80)) x.p++;
            kw = keyword(src + start, x.p - start);
            if (kw) put(&x, kw, line, start, 0, 0, 0, 0);
            else put(&x, TK_IDENT, line, start, jc_strndup(src + start, x.p - start), 0, 0, 0);
            continue;
        }
        if (c >= '0' && c <= '9') { if (!lex_number(&x, line)) { x.p++; } continue; }
        if (c == '.' && x.p + 1 < len && src[x.p + 1] >= '0' && src[x.p + 1] <= '9') {      /* .5 */
            int e = x.p + 1, dv[2];
            char tmp[80];
            int n = 0, kind = TK_DOUBLE;
            tmp[n++] = '0'; tmp[n++] = '.';
            while (e < len && ((src[e] >= '0' && src[e] <= '9') || src[e] == '_') && n < 70) { if (src[e] != '_') tmp[n++] = src[e]; e++; }
            if (e < len && (src[e] == 'e' || src[e] == 'E')) {
                tmp[n++] = 'e'; e++;
                if (e < len && (src[e] == '+' || src[e] == '-')) tmp[n++] = src[e++];
                while (e < len && src[e] >= '0' && src[e] <= '9' && n < 75) tmp[n++] = src[e++];
            }
            if (e < len && (src[e] == 'f' || src[e] == 'F')) { kind = TK_FLOAT; e++; } else if (e < len && (src[e] == 'd' || src[e] == 'D')) e++;
            tmp[n] = 0;
            x.p = e;
            parse_double(tmp, dv);
            if (kind == TK_FLOAT) put(&x, TK_FLOAT, line, start, jc_strdup(tmp), d_tofloat(dv), 0, 0); else put(&x, TK_DOUBLE, line, start, jc_strdup(tmp), dv[0], dv[1], 0);
            continue;
        }
        if (c == '"') { x.p++; if (!lex_string(&x, line)) { while (x.p < len && src[x.p] != '\n') x.p++; } continue; }
        if (c == '\'') {
            unsigned v;
            x.p++;
            if (x.p < len && src[x.p] == '\\') { int e; x.p++; e = escape(&x); if (e < 0) { jc_error(line, "illegal escape character"); continue; } v = (unsigned)e; }
            else if (x.p < len && src[x.p] != '\'' && src[x.p] != '\n') v = decode(&x);
            else { jc_error(line, "empty or malformed character literal"); continue; }
            if (x.p >= len || src[x.p] != '\'') { jc_error(line, "unclosed character literal"); continue; }
            x.p++;
            put(&x, TK_CHAR, line, start, 0, (int)v, 0, 0);
            continue;
        }
        {
            int k = 0, i;
            if (x.p + 2 < len || x.p + 2 == len) {
                for (i = 0; ops3[i]; i++) if (!strncmp(src + x.p, ops3[i], 3)) { put(&x, i == 0 ? TK_SHLEQ : TK_ELLIPSIS, line, start, 0, 0, 0, 0); x.p += 3; k = 1; break; }
            }
            if (k) continue;
            for (i = 0; ops2[i]; i++) if (!strncmp(src + x.p, ops2[i], 2)) { put(&x, ops2k[i], line, start, 0, 0, 0, 0); x.p += 2; k = 1; break; }
            if (k) continue;
        }
        if (strchr("(){}[];,.=<>!~?:+-*/&|^%@", c)) { put(&x, c, line, start, 0, 0, 0, 0); x.p++; continue; }
        jc_error(line, "illegal character '%c'", c < 128 ? c : '?');
        x.p++;
    }
    put(&x, TK_EOF, x.line, x.p, 0, 0, 0, 0);
    *ntok = x.n;
    if (jc_errors() != errs0) { free(x.t); return 0; }
    return x.t;
}
