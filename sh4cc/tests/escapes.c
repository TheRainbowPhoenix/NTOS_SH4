int write(int fd, const void *b, int n);
static void pr(int v) { char b[12]; int n = 0, i; if (v == 0) b[n++] = '0'; while (v) { b[n++] = '0' + v % 10; v /= 10; } for (i = n - 1; i >= 0; i--) write(1, &b[i], 1); write(1, "\n", 1); }
int main(void)
{
    const char *s = "\a\b\f\v\n\t\r\\\"\'\101\x41";
    int i;
    pr('\a'); pr('\b'); pr('\f'); pr('\v'); pr('\n'); pr('\t'); pr('\r'); pr('\\'); pr('\'');
    for (i = 0; i < 13; i++) pr(s[i]);
    return 0;
}
