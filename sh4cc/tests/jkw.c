int write(int fd, const void *b, int n);
static const char *kwnames[] = {
    "abstract", "assert", "boolean", "break", "byte", "case", "catch", "char", "class", "const", "continue",
    "default", "do", "double", "else", "enum", "extends", "final", "finally", "float", "for", "goto", "if",
    "implements", "import", "instanceof", "int", "interface", "long", "native", "new", "package", "private",
    "protected", "public", "return", "short", "static", "strictfp", "super", "switch", "synchronized", "this",
    "throw", "throws", "transient", "try", "void", "volatile", "while", "true", "false", "null", 0
};
static int sl(const char *s) { int n = 0; while (s[n]) n++; return n; }
static int mc(const char *a, const char *b, int n) { for (; n; n--, a++, b++) if (*a != *b) return *a - *b; return 0; }
static int keyword(const char *s, int n)
{
    int i;
    for (i = 0; kwnames[i]; i++)
        if (sl(kwnames[i]) == n && mc(kwnames[i], s, n) == 0) return 100 + i;
    return 0;
}
static void pr(int v) { char b[12]; int n = 0, i; if (v == 0) b[n++] = '0'; while (v) { b[n++] = '0' + v % 10; v /= 10; } for (i = n - 1; i >= 0; i--) write(1, &b[i], 1); write(1, "\n", 1); }
int main(void)
{
    pr(keyword("final", 5)); pr(keyword("static", 6)); pr(keyword("int", 3)); pr(keyword("finally", 7));
    return 0;
}
