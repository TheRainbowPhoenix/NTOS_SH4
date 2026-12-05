int write(int fd, const void *b, int n);
enum {
    TK_EOF = 0, TK_IDENT = 256, TK_INT, TK_LONG, TK_FLOAT, TK_DOUBLE, TK_CHAR, TK_STRING,
    TK_EQ, TK_NE, TK_LE, TK_GE, TK_ANDAND, TK_OROR, TK_INC, TK_DEC, TK_SHL,
    TK_ADDEQ, TK_SUBEQ, TK_MULEQ, TK_DIVEQ, TK_MODEQ, TK_ANDEQ, TK_OREQ, TK_XOREQ, TK_SHLEQ,
    TK_ARROW, TK_COLCOL, TK_ELLIPSIS,
    /* keywords */
    KW_ABSTRACT, KW_ASSERT, KW_BOOLEAN, KW_BREAK, KW_BYTE, KW_CASE, KW_CATCH, KW_CHAR, KW_CLASS, KW_CONST, KW_CONTINUE,
    KW_DEFAULT, KW_DO, KW_DOUBLE, KW_ELSE, KW_ENUM, KW_EXTENDS, KW_FINAL, KW_FINALLY, KW_FLOAT, KW_FOR, KW_GOTO, KW_IF,
    KW_IMPLEMENTS, KW_IMPORT, KW_INSTANCEOF, KW_INT, KW_INTERFACE, KW_LONG, KW_NATIVE, KW_NEW, KW_PACKAGE, KW_PRIVATE,
    KW_PROTECTED, KW_PUBLIC, KW_RETURN, KW_SHORT, KW_STATIC, KW_STRICTFP, KW_SUPER, KW_SWITCH, KW_SYNCHRONIZED, KW_THIS,
    KW_THROW, KW_THROWS, KW_TRANSIENT, KW_TRY, KW_VOID, KW_VOLATILE, KW_WHILE, KW_TRUE, KW_FALSE, KW_NULL
};
enum { M_PUBLIC=1, M_PRIVATE=2, M_PROTECTED=4, M_STATIC=8, M_FINAL=16, M_SYNCHRONIZED=32, M_VOLATILE=64, M_TRANSIENT=128, M_NATIVE=256, M_ABSTRACT=1024, M_STRICT=2048, M_DEFAULT=0x10000 };
static int T[16]; static int I;
static int cur(void) { return T[I]; }
static int tk(int n) { return T[I + n]; }
static int parse_modifiers(void)
{
    int m = 0;
    for (;;) {
        int k = cur();
        switch (k) {
        case KW_PUBLIC: m |= M_PUBLIC; break; case KW_PRIVATE: m |= M_PRIVATE; break; case KW_PROTECTED: m |= M_PROTECTED; break;
        case KW_STATIC: m |= M_STATIC; break; case KW_FINAL: m |= M_FINAL; break; case KW_ABSTRACT: m |= M_ABSTRACT; break;
        case KW_SYNCHRONIZED: if (tk(1) == '(') return m; m |= M_SYNCHRONIZED; break;
        case KW_NATIVE: m |= M_NATIVE; break; case KW_TRANSIENT: m |= M_TRANSIENT; break; case KW_VOLATILE: m |= M_VOLATILE; break;
        case KW_STRICTFP: m |= M_STRICT; break;
        case KW_DEFAULT: if (tk(1) == ':') return m; m |= M_DEFAULT; break;
        default: return m;
        }
        I++;
    }
}
static void pr(int v) { char b[12]; int n = 0, i; if (v == 0) b[n++] = '0'; while (v) { b[n++] = '0' + v % 10; v /= 10; } for (i = n - 1; i >= 0; i--) write(1, &b[i], 1); write(1, "\n", 1); }
int main(void)
{
    T[0] = KW_STATIC; T[1] = KW_FINAL; T[2] = KW_INT; T[3] = TK_IDENT;
    I = 0; pr(parse_modifiers()); pr(I);
    T[0] = KW_PUBLIC; T[1] = KW_STATIC; T[2] = KW_FINAL; T[3] = KW_INT;
    I = 0; pr(parse_modifiers()); pr(I);
    return 0;
}
