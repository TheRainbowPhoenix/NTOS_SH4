/* SH4JC draft: the Java front end's first two pieces, a lexer and a declaration scanner.
 * It reads a .java file and prints the class/interface/field/method skeleton. Method bodies are skipped by brace
 * matching; the planned next step (see README.md) lowers that skeleton to C text for SH4CC, like sh4cpp does.
 * Build on the host:  cc -o sh4jc java/sh4jc.c      Run:  sh4jc java/tests/Hello.java */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <ctype.h>

enum { T_EOF, T_ID, T_NUM, T_STR, T_CHR, T_OP };
static char tok[256];
static int kind;
static FILE *src;
static int line = 1;

static int rd(void) { int c = getc(src); if (c == '\n') line++; return c; }

static void next(void)
{
    int c, n = 0;
    for (;;) {
        c = rd();
        if (c == '/') {
            int d = rd();
            if (d == '/') { while ((c = rd()) != '\n' && c != EOF) ; continue; }
            if (d == '*') { int p = 0; while ((c = rd()) != EOF && !(p == '*' && c == '/')) p = c; continue; }
            ungetc(d, src);
            tok[0] = '/'; tok[1] = 0; kind = T_OP; return;
        }
        if (c == EOF) { kind = T_EOF; tok[0] = 0; return; }
        if (!isspace(c)) break;
    }
    if (isalpha(c) || c == '_' || c == '$') {
        while (isalnum(c) || c == '_' || c == '$') { if (n < 255) tok[n++] = c; c = rd(); }
        ungetc(c, src); tok[n] = 0; kind = T_ID; return;
    }
    if (isdigit(c)) {
        while (isalnum(c) || c == '.') { if (n < 255) tok[n++] = c; c = rd(); }
        ungetc(c, src); tok[n] = 0; kind = T_NUM; return;
    }
    if (c == '"' || c == '\'') {
        int q = c;
        kind = q == '"' ? T_STR : T_CHR;
        while ((c = rd()) != q && c != EOF) { if (c == '\\') rd(); }
        strcpy(tok, q == '"' ? "\"...\"" : "'.'"); return;
    }
    tok[0] = c; tok[1] = 0; kind = T_OP;
}

static int is(const char *s) { return kind != T_STR && kind != T_CHR && strcmp(tok, s) == 0; }

static void skip_block(void)      /* current token is '{' */
{
    int depth = 0;
    do {
        if (is("{")) depth++;
        else if (is("}")) depth--;
        next();
    } while (depth > 0 && kind != T_EOF);
}

static int is_modifier(void)
{
    static const char *m[] = { "public", "private", "protected", "static", "final", "abstract", "native",
                               "synchronized", "transient", "volatile", 0 };
    int i;
    for (i = 0; m[i]; i++) if (is(m[i])) return 1;
    return 0;
}

static void type_name(char *out)  /* Type, Type[], pkg.Type */
{
    out[0] = 0;
    strcat(out, tok); next();
    while (is(".")) { strcat(out, "."); next(); strcat(out, tok); next(); }
    while (is("[")) { strcat(out, "[]"); next(); if (is("]")) next(); }
}

static void member(const char *cls)
{
    char mods[128] = "", type[128], name[128];
    while (is_modifier()) { strcat(mods, tok); strcat(mods, " "); next(); }
    if (is("{")) { printf("  %sinitializer\n", mods); skip_block(); return; }
    type_name(type);
    if (is("(")) {                       /* constructor: the "type" was the class name */
        strcpy(name, type); type[0] = 0;
    } else {
        strcpy(name, tok); next();
    }
    if (is("(")) {
        int params = 0, depth = 0;
        do {
            if (is("(")) depth++; else if (is(")")) depth--; else if (is(",") ) params++;
            next();
        } while (depth > 0 && kind != T_EOF);
        if (is("throws")) { while (!is("{") && !is(";")) next(); }
        printf("  %s%s %s.%s (%d+ params)\n", mods, type[0] ? type : "<init>", cls, name, params);
        if (is("{")) skip_block(); else next();
        return;
    }
    printf("  %sfield %s %s.%s\n", mods, type, cls, name);
    while (!is(";") && kind != T_EOF) { if (is("{")) skip_block(); else next(); }
    next();
}

static void class_decl(void)
{
    char mods[128] = "", name[128], super[128] = "", ifaces[256] = "";
    while (is_modifier()) { strcat(mods, tok); strcat(mods, " "); next(); }
    printf("%s%s ", mods, is("interface") ? "interface" : "class");
    next(); strcpy(name, tok); next();
    if (is("extends")) { next(); type_name(super); }
    if (is("implements")) {
        do { next(); type_name(name + strlen(name) + 1); strcat(ifaces, name + strlen(name) + 1); strcat(ifaces, " "); } while (is(","));
    }
    printf("%s", name);
    if (super[0]) printf(" extends %s", super);
    if (ifaces[0]) printf(" implements %s", ifaces);
    printf("\n");
    if (!is("{")) return;
    next();
    while (!is("}") && kind != T_EOF) member(name);
    next();
}

int main(int argc, char **argv)
{
    if (argc < 2 || !(src = fopen(argv[1], "r"))) { fprintf(stderr, "usage: sh4jc File.java\n"); return 1; }
    next();
    while (kind != T_EOF) {
        if (is("package") || is("import")) { while (!is(";") && kind != T_EOF) next(); next(); }
        else if (is_modifier() || is("class") || is("interface")) {
            char save[16];
            (void)save;
            while (is_modifier()) { /* peek past modifiers is not needed: class_decl handles them */ break; }
            class_decl();
        }
        else next();
    }
    return 0;
}
