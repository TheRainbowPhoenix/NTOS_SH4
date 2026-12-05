/* jcparse.c: recursive-descent parser for Java 1.3 .. 8 (without lambdas' bodies being compiled: they parse into N_LAMBDA) */
#include "jc.h"


static Tok *T;
static int NT, I;
static const char *SRC;

Node *jc_node(int kind, int line)
{
    Node *n = (Node *)jc_alloc(sizeof(Node));
    n->kind = (short)kind;
    n->line = line;
    return n;
}
int jc_list_len(Node *n) { int k = 0; for (; n; n = n->next) k++; return k; }
static Node *mk(int kind) { return jc_node(kind, T[I < NT ? I : NT - 1].line); }
static int tk(int k) { return I + k < NT ? T[I + k].kind : TK_EOF; }
static int cur(void) { return T[I].kind; }
static int line_now(void) { return T[I].line; }
static const char *tkname(int k)
{
    static char b[40];
    if (k == TK_EOF) return "end of file";
    if (k == TK_IDENT) return "identifier";
    if (k < 256) { sprintf(b, "'%c'", k); return b; }
    if (k >= KW_ABSTRACT && k <= KW_NULL) {
        static const char *names[] = { "abstract", "assert", "boolean", "break", "byte", "case", "catch", "char", "class", "const", "continue",
            "default", "do", "double", "else", "enum", "extends", "final", "finally", "float", "for", "goto", "if", "implements", "import",
            "instanceof", "int", "interface", "long", "native", "new", "package", "private", "protected", "public", "return", "short",
            "static", "strictfp", "super", "switch", "synchronized", "this", "throw", "throws", "transient", "try", "void", "volatile",
            "while", "true", "false", "null" };
        sprintf(b, "'%s'", names[k - KW_ABSTRACT]);
        return b;
    }
    switch (k) {
    case TK_INT: case TK_LONG: case TK_FLOAT: case TK_DOUBLE: return "number";
    case TK_CHAR: return "character literal";
    case TK_STRING: return "string literal";
    case TK_EQ: return "'=='"; case TK_NE: return "'!='"; case TK_LE: return "'<='"; case TK_GE: return "'>='";
    case TK_ANDAND: return "'&&'"; case TK_OROR: return "'||'"; case TK_ARROW: return "'->'"; case TK_COLCOL: return "'::'";
    }
    return "token";
}
static void fail(const char *what)
{
    jc_fatal(line_now(), "%s expected, found %s", what, tkname(cur()));
}
static int accept(int k) { if (cur() == k) { I++; return 1; } return 0; }
static void expect(int k)
{
    if (cur() == k) { I++; return; }
    fail(tkname(k));
}
static char *ident(void)
{
    char *s;
    if (cur() != TK_IDENT) fail("identifier");
    s = T[I].text;
    I++;
    return s;
}
static void append(Node **head, Node **tail, Node *n)
{
    if (!*head) *head = n; else (*tail)->next = n;
    *tail = n;
}

/* ---------------------------------------------------------------- lookahead: can a type start here, how long is it */
static int is_prim(int k) { return k == KW_BOOLEAN || k == KW_BYTE || k == KW_CHAR || k == KW_SHORT || k == KW_INT || k == KW_LONG || k == KW_FLOAT || k == KW_DOUBLE; }
static int skip_targs(int p);
/* returns the position after a type starting at p, or -1 */
static int skip_type(int p)
{
    int k = p < NT ? T[p].kind : TK_EOF;
    if (is_prim(k)) p++;
    else if (k == TK_IDENT) {
        p++;
        for (;;) {
            if (p < NT && T[p].kind == '<') { p = skip_targs(p); if (p < 0) return -1; }
            if (p + 1 < NT && T[p].kind == '.' && T[p + 1].kind == TK_IDENT) { p += 2; continue; }
            break;
        }
    } else return -1;
    while (p + 1 < NT && T[p].kind == '[' && T[p + 1].kind == ']') p += 2;
    return p;
}
static int skip_targs(int p)                       /* at '<': returns position after the matching '>' */
{
    p++;
    if (p < NT && T[p].kind == '>') return p + 1;   /* diamond */
    for (;;) {
        if (p < NT && T[p].kind == '?') {
            p++;
            if (p < NT && (T[p].kind == KW_EXTENDS || T[p].kind == KW_SUPER)) { p = skip_type(p + 1); if (p < 0) return -1; }
        } else { p = skip_type(p); if (p < 0) return -1; }
        if (p < NT && T[p].kind == ',') { p++; continue; }
        if (p < NT && T[p].kind == '>') return p + 1;
        return -1;
    }
}

/* ---------------------------------------------------------------- types */
static Node *parse_type(void);
static Node *parse_targs(void)                    /* at '<' */
{
    Node *head = 0, *tail = 0;
    expect('<');
    if (cur() == '>') { I++; return jc_node(N_TYPE, line_now()); }      /* diamond: an empty marker node */
    for (;;) {
        Node *t;
        if (cur() == '?') {
            t = mk(N_TYPE); I++;
            t->name = "?"; t->ival2 = 1;
            if (cur() == KW_EXTENDS) { I++; t->b = parse_type(); }
            else if (cur() == KW_SUPER) { I++; t->b = parse_type(); t->op = 1; }
        } else t = parse_type();
        append(&head, &tail, t);
        if (!accept(',')) break;
    }
    expect('>');
    return head;
}
static Node *parse_type(void)
{
    Node *t = mk(N_TYPE);
    int k = cur();
    if (is_prim(k)) {
        static const char *pn[] = { "boolean", "byte", "char", "short", "int", "long", "float", "double" };
        t->name = (char *)pn[k == KW_BOOLEAN ? 0 : k == KW_BYTE ? 1 : k == KW_CHAR ? 2 : k == KW_SHORT ? 3 : k == KW_INT ? 4 : k == KW_LONG ? 5 : k == KW_FLOAT ? 6 : 7];
        I++;
    } else if (k == TK_IDENT) {
        char buf[300];
        int n = 0;
        for (;;) {
            char *id = ident();
            int l = (int)strlen(id);
            if (n + l + 2 >= (int)sizeof buf) { jc_fatal(line_now(), "type name too long"); return t; }
            memcpy(buf + n, id, l); n += l;
            if (cur() == '<') t->a = parse_targs();
            if (cur() == '.' && tk(1) == TK_IDENT) { buf[n++] = '.'; I++; t->a = 0; continue; }
            break;
        }
        buf[n] = 0;
        t->name = jc_strdup(buf);
    } else if (k == KW_VOID) { t->name = "void"; I++; }
    else fail("type");
    while (cur() == '[' && tk(1) == ']') { I += 2; t->ival++; }
    return t;
}

/* ---------------------------------------------------------------- annotations and modifiers */
static void skip_parens(void)
{
    int d = 0;
    do {
        if (cur() == '(') d++; else if (cur() == ')') d--;
        else if (cur() == TK_EOF) { fail("')'"); return; }
        I++;
    } while (d > 0);
}
static void skip_annotation(void)                  /* at '@' */
{
    I++;
    ident();
    while (cur() == '.' && tk(1) == TK_IDENT) { I += 2; }
    if (cur() == '(') skip_parens();
}
static int parse_modifiers(void)
{
    int m = 0;
    for (;;) {
        int k = cur();
        if (k == '@' && tk(1) != KW_INTERFACE) { skip_annotation(); continue; }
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

/* ---------------------------------------------------------------- expressions */
static Node *parse_expr(void);
static Node *parse_unary(void);
static Node *parse_block(void);
static Node *parse_stmt(void);
static Node *parse_class_decl(int mods);
static Node *parse_class_body(Node *cls);

static Node *parse_args(void)                       /* at '(' : returns the argument list */
{
    Node *head = 0, *tail = 0;
    expect('(');
    if (!accept(')')) {
        for (;;) {
            append(&head, &tail, parse_expr());
            if (accept(',')) continue;
            expect(')');
            break;
        }
    }
    return head;
}
static Node *parse_array_init(void)
{
    Node *n = mk(N_ARRAYLIT), *head = 0, *tail = 0;
    expect('{');
    while (cur() != '}') {
        Node *e = cur() == '{' ? parse_array_init() : parse_expr();
        append(&head, &tail, e);
        if (!accept(',')) break;
    }
    expect('}');
    n->a = head;
    return n;
}
static Node *parse_new(Node *outer)
{
    Node *n = mk(N_NEW);
    Node *t;
    expect(KW_NEW);
    /* element type without dims */
    {
        Node *tt = mk(N_TYPE);
        if (is_prim(cur())) {
            int save_i = I;
            (void)save_i;
            t = mk(N_TYPE);
            {
                static const char *pn[] = { "boolean", "byte", "char", "short", "int", "long", "float", "double" };
                int k2 = cur();
                t->name = (char *)pn[k2 == KW_BOOLEAN ? 0 : k2 == KW_BYTE ? 1 : k2 == KW_CHAR ? 2 : k2 == KW_SHORT ? 3 : k2 == KW_INT ? 4 : k2 == KW_LONG ? 5 : k2 == KW_FLOAT ? 6 : 7];
            }
            I++;
        }
        else {
            char buf[300];
            int len = 0;
            for (;;) {
                char *id = ident();
                int l = (int)strlen(id);
                memcpy(buf + len, id, l); len += l;
                if (cur() == '<') tt->a = parse_targs();
                if (cur() == '.' && tk(1) == TK_IDENT) { buf[len++] = '.'; I++; continue; }
                break;
            }
            buf[len] = 0;
            tt->name = jc_strdup(buf);
            t = tt;
        }
    }
    if (cur() == '[') {
        Node *na = mk(N_NEWARRAY), *head = 0, *tail = 0;
        int extra = 0;
        na->line = n->line;
        na->a = t;
        while (cur() == '[') {
            I++;
            if (cur() == ']') { I++; extra++; }
            else {
                if (extra) fail("']'");
                append(&head, &tail, parse_expr());
                expect(']');
            }
        }
        na->b = head;
        na->ival = extra;
        if (cur() == '{') {
            if (head) fail("no array dimensions before an initializer");
            na->c = parse_array_init();
        } else if (!head) fail("array dimension or initializer");
        return na;
    }
    n->a = t;
    n->b = parse_args();
    n->d = outer;
    if (cur() == '{') {
        Node *cls = jc_node(N_CLASS, line_now());
        cls->op = 1;
        cls->name = 0;
        parse_class_body(cls);
        n->c = cls;
    }
    return n;
}
static int lambda_ahead(void)
{
    /* IDENT -> | ( ... ) -> */
    int p;
    if (cur() == TK_IDENT && tk(1) == TK_ARROW) return 1;
    if (cur() != '(') return 0;
    p = I + 1;
    for (;;) {
        int d = 1;
        while (p < NT && d > 0) { if (T[p].kind == '(') d++; else if (T[p].kind == ')') d--; p++; }
        return p < NT && T[p].kind == TK_ARROW;
    }
}
static Node *parse_lambda(void)
{
    Node *n = mk(N_LAMBDA), *head = 0, *tail = 0;
    if (cur() == TK_IDENT) { Node *p = mk(N_PARAM); p->name = ident(); append(&head, &tail, p); }
    else {
        expect('(');
        while (cur() != ')') {
            Node *p = mk(N_PARAM);
            if (cur() == TK_IDENT && (tk(1) == ',' || tk(1) == ')')) p->name = ident();
            else { parse_modifiers(); p->a = parse_type(); p->name = ident(); }
            append(&head, &tail, p);
            if (!accept(',')) break;
        }
        expect(')');
    }
    expect(TK_ARROW);
    n->a = head;
    n->b = cur() == '{' ? parse_block() : parse_expr();
    return n;
}
static Node *lit(int op)
{
    Node *n = mk(N_LIT);
    n->op = (short)op;
    return n;
}
static Node *parse_primary(void)
{
    Node *n;
    int k = cur();
    switch (k) {
    case TK_INT: n = lit(L_INT); n->ival = T[I].v0; n->ival2 = 0; n->flags = T[I].flag; n->name = T[I].text; I++; return n;
    case TK_LONG: n = lit(L_LONG); n->ival = T[I].v0; n->ival2 = T[I].v1; n->flags = T[I].flag; n->name = T[I].text; I++; return n;
    case TK_FLOAT: n = lit(L_FLOAT); n->ival = T[I].v0; n->name = T[I].text; I++; return n;
    case TK_DOUBLE: n = lit(L_DOUBLE); n->ival = T[I].v0; n->ival2 = T[I].v1; n->name = T[I].text; I++; return n;
    case TK_CHAR: n = lit(L_CHAR); n->ival = T[I].v0; I++; return n;
    case TK_STRING: n = lit(L_STRING); n->name = T[I].text; n->ival = T[I].v0; I++; return n;
    case KW_TRUE: n = lit(L_BOOL); n->ival = 1; I++; return n;
    case KW_FALSE: n = lit(L_BOOL); n->ival = 0; I++; return n;
    case KW_NULL: n = lit(L_NULL); I++; return n;
    case KW_THIS:
        I++;
        if (cur() == '(') { n = mk(N_CALL); n->name = "this"; n->b = parse_args(); n->op = 2; return n; }
        return mk(N_THIS);
    case KW_SUPER:
        I++;
        if (cur() == '(') { n = mk(N_CALL); n->name = "super"; n->b = parse_args(); n->op = 3; return n; }
        n = mk(N_SUPER);
        return n;
    case KW_NEW: return parse_new(0);
    case '(': {
        if (lambda_ahead()) return parse_lambda();
        I++;
        n = mk(N_PAREN);
        n->a = parse_expr();
        expect(')');
        return n;
    }
    case TK_IDENT:
        if (tk(1) == TK_ARROW) return parse_lambda();
        n = mk(N_NAME);
        n->name = ident();
        if (cur() == '(') {
            Node *c = mk(N_CALL);
            c->line = n->line;
            c->name = n->name;
            c->b = parse_args();
            return c;
        }
        return n;
    case KW_VOID: case KW_INT: case KW_LONG: case KW_SHORT: case KW_BYTE: case KW_CHAR: case KW_BOOLEAN: case KW_FLOAT: case KW_DOUBLE: {
        Node *t = parse_type();
        n = mk(N_CLASSLIT);
        n->a = t;
        expect('.');
        expect(KW_CLASS);
        return n;
    }
    }
    fail("expression");
    return mk(N_LIT);
}
static Node *parse_postfix_ops(Node *e)
{
    for (;;) {
        int k = cur();
        if (k == '.') {
            I++;
            if (cur() == KW_NEW) { e = parse_new(e); continue; }
            if (cur() == KW_CLASS) {                       /* Name.class */
                Node *c = mk(N_CLASSLIT), *t = mk(N_TYPE);
                I++;
                c->line = e->line;
                {
                    /* rebuild the dotted name from the expression */
                    char buf[300];
                    int n = 0;
                    Node *p = e;
                    char *parts[20];
                    int np = 0;
                    while (p && np < 20) {
                        if (p->kind == N_FIELD) { parts[np++] = p->name; p = p->a; }
                        else if (p->kind == N_NAME) { parts[np++] = p->name; p = 0; }
                        else { jc_fatal(line_now(), "illegal .class expression"); return e; }
                    }
                    while (np-- > 0) { int l = (int)strlen(parts[np]); memcpy(buf + n, parts[np], l); n += l; if (np) buf[n++] = '.'; }
                    buf[n] = 0;
                    t->name = jc_strdup(buf);
                }
                c->a = t;
                e = c;
                continue;
            }
            if (cur() == KW_THIS) { Node *t = mk(N_THIS); I++; t->a = e; e = t; continue; }       /* Outer.this */
            if (cur() == KW_SUPER) { Node *t = mk(N_SUPER); I++; t->a = e; e = t; continue; }    /* Iface.super.m() */
            if (cur() == '<') { parse_targs(); }                                                  /* explicit method type arguments */
            {
                char *id = ident();
                if (cur() == '(') {
                    Node *c = mk(N_CALL);
                    c->line = e->line;
                    c->a = e; c->name = id; c->b = parse_args();
                    if (e->kind == N_SUPER) c->op = 1;
                    e = c;
                } else {
                    Node *f = mk(N_FIELD);
                    f->a = e; f->name = id;
                    e = f;
                }
            }
            continue;
        }
        if (k == '[' && tk(1) == ']') {                    /* Type[].class */
            Node *c = mk(N_CLASSLIT), *t = mk(N_TYPE);
            char buf[300];
            int n = 0;
            Node *p = e;
            char *parts[20];
            int np = 0;
            while (cur() == '[' && tk(1) == ']') { I += 2; t->ival++; }
            expect('.');
            expect(KW_CLASS);
            while (p && np < 20) {
                if (p->kind == N_FIELD) { parts[np++] = p->name; p = p->a; }
                else if (p->kind == N_NAME) { parts[np++] = p->name; p = 0; }
                else { jc_fatal(line_now(), "illegal .class expression"); return e; }
            }
            while (np-- > 0) { int l = (int)strlen(parts[np]); memcpy(buf + n, parts[np], l); n += l; if (np) buf[n++] = '.'; }
            buf[n] = 0;
            t->name = jc_strdup(buf);
            c->a = t;
            c->line = e->line;
            e = c;
            continue;
        }
        if (k == '[') {
            Node *x = mk(N_INDEX);
            I++;
            x->a = e; x->b = parse_expr();
            expect(']');
            e = x;
            continue;
        }
        if (k == TK_COLCOL) {
            jc_fatal(line_now(), "method references are not supported");
            return e;
        }
        if (k == TK_INC || k == TK_DEC) { Node *p = mk(N_POSTFIX); I++; p->op = (short)k; p->a = e; e = p; continue; }
        return e;
    }
}
static int is_cast_follow(int k)
{
    return k == TK_IDENT || k == TK_INT || k == TK_LONG || k == TK_FLOAT || k == TK_DOUBLE || k == TK_CHAR || k == TK_STRING ||
           k == '(' || k == '!' || k == '~' || k == KW_THIS || k == KW_NEW || k == KW_SUPER || k == KW_TRUE || k == KW_FALSE || k == KW_NULL ||
           is_prim(k);
}
static Node *parse_unary(void)
{
    int k = cur();
    if (k == '+' || k == '-' || k == '!' || k == '~' || k == TK_INC || k == TK_DEC) {
        Node *n = mk(N_UNARY);
        I++;
        n->op = (short)k;
        n->a = parse_unary();
        if (k == '-' && n->a->kind == N_LIT && (n->a->op == L_INT || n->a->op == L_LONG) && !n->a->flags && n->a->aux == 0) {
            n->a->aux = 1;                          /* mark: a decimal literal directly under '-' may be 2^31 / 2^63 */
        }
        return n;
    }
    if (k == '(') {
        int p = skip_type(I + 1);
        if (p > 0 && p < NT && T[p].kind == ')') {
            int prim = is_prim(T[I + 1].kind) && p == I + 2;
            int nk = p + 1 < NT ? T[p + 1].kind : TK_EOF;
            if (prim || (is_cast_follow(nk) && !(nk == TK_IDENT && T[I + 1].kind == TK_IDENT && 0))) {
                if (!lambda_ahead()) {
                    Node *n = mk(N_CAST);
                    I++;
                    n->a = parse_type();
                    expect(')');
                    n->b = parse_unary();
                    return n;
                }
            }
        }
    }
    return parse_postfix_ops(parse_primary());
}
/* binary operator at the current position: returns its code and sets *ntok to the tokens it uses; 0 if none */
static int binop(int *ntok, int *prec)
{
    int k = cur();
    *ntok = 1;
    switch (k) {
    case TK_OROR: *prec = 1; return k;
    case TK_ANDAND: *prec = 2; return k;
    case '|': *prec = 3; return k;
    case '^': *prec = 4; return k;
    case '&': *prec = 5; return k;
    case TK_EQ: case TK_NE: *prec = 6; return k;
    case '<': case TK_LE: case TK_GE: *prec = 7; return k;
    case KW_INSTANCEOF: *prec = 7; return k;
    case '>':
        if (tk(1) == '>' && T[I + 1].pos == T[I].pos + 1) {
            if (tk(2) == '>' && T[I + 2].pos == T[I].pos + 2) {
                if (tk(3) == TK_GE && T[I + 3].pos == T[I].pos + 3) return 0;            /* >>>= */
                *ntok = 3; *prec = 8; return OP_USHR;
            }
            if (tk(2) == TK_GE && T[I + 2].pos == T[I].pos + 2) return 0;                /* >>= */
            *ntok = 2; *prec = 8; return OP_SHR;
        }
        if (tk(1) == TK_GE && T[I + 1].pos == T[I].pos + 1) return 0;                        /* >>= */
        *prec = 7; return k;
    case TK_SHL: *prec = 8; return k;
    case '+': case '-': *prec = 9; return k;
    case '*': case '/': case '%': *prec = 10; return k;
    }
    return 0;
}
static Node *parse_binary(int minprec)
{
    Node *l = parse_unary();
    for (;;) {
        int nt, prec, op = binop(&nt, &prec);
        Node *n;
        if (!op || prec < minprec) return l;
        n = mk(N_BINARY);
        n->line = line_now();
        I += nt;
        if (op == KW_INSTANCEOF) {
            n->kind = N_INSTANCEOF;
            n->a = l;
            n->b = parse_type();
            l = n;
            continue;
        }
        n->op = (short)op;
        n->a = l;
        n->b = parse_binary(prec + 1);
        l = n;
    }
}
/* assignment operator at the current position; sets *ntok */
static int assignop(int *ntok)
{
    int k = cur();
    *ntok = 1;
    if (k == '=') return '=';
    if (k >= TK_ADDEQ && k <= TK_SHLEQ) return k;
    if (k == '>') {
        if (tk(1) == TK_GE && T[I + 1].pos == T[I].pos + 1) { *ntok = 2; return OP_SHREQ; }
        if (tk(1) == '>' && tk(2) == TK_GE && T[I + 1].pos == T[I].pos + 1 && T[I + 2].pos == T[I].pos + 2) { *ntok = 3; return OP_USHREQ; }
    }
    return 0;
}
static Node *parse_expr(void)
{
    Node *l, *n;
    int nt, op;
    if (lambda_ahead()) return parse_lambda();
    l = parse_binary(1);
    if (cur() == '?') {
        n = mk(N_COND);
        I++;
        n->a = l;
        n->b = parse_expr();
        expect(':');
        n->c = parse_expr();
        return n;
    }
    op = assignop(&nt);
    if (op) {
        n = mk(N_ASSIGN);
        I += nt;
        n->op = (short)op;
        n->a = l;
        n->b = parse_expr();
        return n;
    }
    return l;
}

/* ---------------------------------------------------------------- statements */
static Node *parse_vardecls(Node *type, int mods)      /* declarators after the type; returns N_LOCAL */
{
    Node *loc = mk(N_LOCAL), *head = 0, *tail = 0;
    loc->a = type;
    loc->flags = mods;
    for (;;) {
        Node *v = mk(N_VARDECL);
        v->name = ident();
        while (cur() == '[' && tk(1) == ']') { I += 2; v->ival++; }
        if (accept('=')) v->a = cur() == '{' ? parse_array_init() : parse_expr();
        append(&head, &tail, v);
        if (!accept(',')) break;
    }
    loc->b = head;
    return loc;
}
static int local_decl_ahead(void)
{
    int p;
    if (is_prim(cur())) return 1;
    if (cur() != TK_IDENT) return 0;
    p = skip_type(I);
    return p > 0 && p < NT && T[p].kind == TK_IDENT && (p + 1 < NT) && (T[p + 1].kind == '=' || T[p + 1].kind == ';' || T[p + 1].kind == ',' ||
        T[p + 1].kind == '[' || T[p + 1].kind == ':');
}
static Node *parse_block(void)
{
    Node *b = mk(N_BLOCK), *head = 0, *tail = 0;
    expect('{');
    while (cur() != '}') {
        if (cur() == TK_EOF) { fail("'}'"); break; }
        append(&head, &tail, parse_stmt());
    }
    I++;
    b->a = head;
    return b;
}
static Node *parse_switch(void)
{
    Node *s = mk(N_SWITCH), *head = 0, *tail = 0;
    expect(KW_SWITCH);
    expect('(');
    s->a = parse_expr();
    expect(')');
    expect('{');
    while (cur() != '}') {
        Node *c = mk(N_CASE), *lh = 0, *lt = 0, *sh = 0, *st = 0;
        if (cur() == KW_DEFAULT) { I++; c->op = 1; expect(':'); }
        else {
            expect(KW_CASE);
            for (;;) {
                append(&lh, &lt, parse_expr());
                if (!accept(',')) break;
            }
            expect(':');
        }
        c->a = lh;
        while (cur() != KW_CASE && cur() != KW_DEFAULT && cur() != '}') {
            if (cur() == TK_EOF) { fail("'}'"); return s; }
            append(&sh, &st, parse_stmt());
        }
        c->b = sh;
        append(&head, &tail, c);
    }
    I++;
    s->b = head;
    return s;
}
static Node *parse_try(void)
{
    Node *t = mk(N_TRY), *ch = 0, *ct = 0, *rh = 0, *rt = 0;
    expect(KW_TRY);
    if (accept('(')) {
        while (cur() != ')') {
            int mods = parse_modifiers();
            if (local_decl_ahead() || is_prim(cur())) {
                Node *ty = parse_type(), *loc = mk(N_LOCAL), *v = mk(N_VARDECL);
                loc->a = ty; loc->flags = mods | M_FINAL;
                v->name = ident(); expect('='); v->a = parse_expr();
                loc->b = v;
                append(&rh, &rt, loc);
            } else append(&rh, &rt, parse_expr());
            if (!accept(';')) break;
        }
        expect(')');
    }
    t->a = rh;
    t->b = parse_block();
    while (cur() == KW_CATCH) {
        Node *c = mk(N_CATCH), *th = 0, *tt = 0;
        I++;
        expect('(');
        parse_modifiers();
        for (;;) { append(&th, &tt, parse_type()); if (!accept('|')) break; }
        c->a = th;
        c->name = ident();
        expect(')');
        c->b = parse_block();
        append(&ch, &ct, c);
    }
    t->c = ch;
    if (accept(KW_FINALLY)) t->d = parse_block();
    if (!ch && !t->d && !rh) jc_error(t->line, "'try' without 'catch', 'finally' or resource declarations");
    return t;
}
static Node *parse_stmt(void)
{
    Node *n;
    int k = cur();
    switch (k) {
    case '{': return parse_block();
    case ';': n = mk(N_EMPTY); I++; return n;
    case KW_IF:
        n = mk(N_IF); I++; expect('('); n->a = parse_expr(); expect(')'); n->b = parse_stmt();
        if (accept(KW_ELSE)) n->c = parse_stmt();
        return n;
    case KW_WHILE: n = mk(N_WHILE); I++; expect('('); n->a = parse_expr(); expect(')'); n->b = parse_stmt(); return n;
    case KW_DO:
        n = mk(N_DO); I++; n->b = parse_stmt(); expect(KW_WHILE); expect('('); n->a = parse_expr(); expect(')'); expect(';');
        return n;
    case KW_FOR: {
        int mods;
        I++;
        expect('(');
        mods = parse_modifiers();
        if (local_decl_ahead() || (mods && (is_prim(cur()) || cur() == TK_IDENT))) {
            int save = I;
            Node *ty = parse_type();
            if (cur() == TK_IDENT && tk(1) == ':') {
                n = mk(N_FOREACH);
                n->a = ty; n->name = ident(); I++;
                n->b = parse_expr(); expect(')');
                n->c = parse_stmt();
                n->flags = mods;
                return n;
            }
            I = save;
            ty = parse_type();
            n = mk(N_FOR);
            n->a = parse_vardecls(ty, mods);
        } else {
            Node *head = 0, *tail = 0;
            n = mk(N_FOR);
            if (cur() != ';') {
                for (;;) {
                    Node *e = mk(N_EXPRSTMT);
                    e->a = parse_expr();
                    append(&head, &tail, e);
                    if (!accept(',')) break;
                }
            }
            n->a = head;
        }
        expect(';');
        if (cur() != ';') n->b = parse_expr();
        expect(';');
        if (cur() != ')') {
            Node *head = 0, *tail = 0;
            for (;;) {
                Node *e = mk(N_EXPRSTMT);
                e->a = parse_expr();
                append(&head, &tail, e);
                if (!accept(',')) break;
            }
            n->c = head;
        }
        expect(')');
        n->d = parse_stmt();
        return n;
    }
    case KW_RETURN: n = mk(N_RETURN); I++; if (cur() != ';') n->a = parse_expr(); expect(';'); return n;
    case KW_BREAK: n = mk(N_BREAK); I++; if (cur() == TK_IDENT) n->name = ident(); expect(';'); return n;
    case KW_CONTINUE: n = mk(N_CONTINUE); I++; if (cur() == TK_IDENT) n->name = ident(); expect(';'); return n;
    case KW_THROW: n = mk(N_THROW); I++; n->a = parse_expr(); expect(';'); return n;
    case KW_TRY: return parse_try();
    case KW_SWITCH: return parse_switch();
    case KW_SYNCHRONIZED: n = mk(N_SYNC); I++; expect('('); n->a = parse_expr(); expect(')'); n->b = parse_block(); return n;
    case KW_ASSERT:
        n = mk(N_ASSERT); I++; n->a = parse_expr();
        if (accept(':')) n->b = parse_expr();
        expect(';');
        return n;
    case KW_CLASS: case KW_INTERFACE: case KW_ENUM: case KW_ABSTRACT: case KW_FINAL: case KW_STATIC: case '@': {
        int mods = parse_modifiers();
        if (cur() == KW_CLASS || cur() == KW_INTERFACE || cur() == KW_ENUM) {
            n = mk(N_LOCALCLASS);
            n->a = parse_class_decl(mods);
            return n;
        }
        {
            Node *ty = parse_type(), *loc = parse_vardecls(ty, mods);
            expect(';');
            return loc;
        }
    }
    }
    if (k == TK_IDENT && tk(1) == ':' ) {
        n = mk(N_LABEL); n->name = ident(); I++;
        n->a = parse_stmt();
        return n;
    }
    if (local_decl_ahead()) {
        Node *ty = parse_type(), *loc = parse_vardecls(ty, 0);
        expect(';');
        return loc;
    }
    n = mk(N_EXPRSTMT);
    n->a = parse_expr();
    expect(';');
    return n;
}

/* ---------------------------------------------------------------- declarations */
static Node *parse_params(int *varargs)
{
    Node *head = 0, *tail = 0;
    expect('(');
    if (!accept(')')) {
        for (;;) {
            Node *p = mk(N_PARAM);
            p->flags = parse_modifiers();
            p->a = parse_type();
            if (accept(TK_ELLIPSIS)) { p->a->ival++; p->flags |= M_VARARGS; *varargs = 1; }
            p->name = ident();
            while (cur() == '[' && tk(1) == ']') { I += 2; p->a->ival++; }
            append(&head, &tail, p);
            if (accept(',')) continue;
            expect(')');
            break;
        }
    }
    return head;
}
static Node *parse_tparams(void)                    /* at '<' : N_TPARAM list: name, a = bound list */
{
    Node *head = 0, *tail = 0;
    expect('<');
    for (;;) {
        Node *p = mk(N_TPARAM), *bh = 0, *bt = 0;
        while (cur() == '@') skip_annotation();
        p->name = ident();
        if (accept(KW_EXTENDS)) { for (;;) { append(&bh, &bt, parse_type()); if (!accept('&')) break; } }
        p->a = bh;
        append(&head, &tail, p);
        if (!accept(',')) break;
    }
    expect('>');
    return head;
}
static void parse_member(Node *cls, Node **head, Node **tail)
{
    int mods, isiface = cls->op == 2 || cls->op == 4;
    Node *m, *tparams = 0;
    int line = line_now();
    if (accept(';')) return;
    if (cur() == '{') {                                      /* instance initializer */
        m = mk(N_INIT);
        m->a = parse_block();
        append(head, tail, m);
        return;
    }
    if (cur() == KW_STATIC && tk(1) == '{') {
        m = mk(N_INIT);
        I++;
        m->flags = M_STATIC;
        m->a = parse_block();
        append(head, tail, m);
        return;
    }
    mods = parse_modifiers();
    if (cur() == KW_CLASS || cur() == KW_INTERFACE || cur() == KW_ENUM || (cur() == '@' && tk(1) == KW_INTERFACE)) {
        append(head, tail, parse_class_decl(mods));
        return;
    }
    if (cur() == '<') tparams = parse_tparams();
    if (cur() == TK_IDENT && cls->name && !strcmp(T[I].text, cls->name) && tk(1) == '(') {     /* constructor */
        int va = 0;
        m = mk(N_METHOD);
        m->line = line;
        m->name = "<init>";
        m->flags = mods;
        m->aux2 = 0;
        I++;
        m->b = parse_params(&va);
        if (va) m->flags |= M_VARARGS;
        if (accept(KW_THROWS)) { Node *h = 0, *t = 0; for (;;) { append(&h, &t, parse_type()); if (!accept(',')) break; } m->d = h; }
        m->c = parse_block();
        m->a = 0;
        m->ival = 1;                                        /* constructor marker */
        m->ival2 = 0;
        m->sym = (void *)tparams;
        append(head, tail, m);
        return;
    }
    {
        Node *ty = parse_type();
        char *name = ident();
        if (cur() == '(') {
            int va = 0;
            m = mk(N_METHOD);
            m->line = line;
            m->name = name;
            m->flags = mods;
            if (isiface) { m->flags |= M_PUBLIC; if (!(mods & (M_STATIC | M_DEFAULT | M_PRIVATE))) m->flags |= M_ABSTRACT; }
            m->a = ty;
            m->b = parse_params(&va);
            if (va) m->flags |= M_VARARGS;
            while (cur() == '[' && tk(1) == ']') { I += 2; ty->ival++; }
            if (accept(KW_THROWS)) { Node *h = 0, *t = 0; for (;;) { append(&h, &t, parse_type()); if (!accept(',')) break; } m->d = h; }
            if (cur() == KW_DEFAULT && cls->op == 4) { I++; if (cur() == '{') parse_array_init(); else parse_expr(); }   /* annotation default */
            if (cur() == '{') { m->c = parse_block(); m->flags &= ~M_ABSTRACT; }
            else { if (!accept(';')) fail("'{' or ';'"); }
            m->sym = (void *)tparams;
            append(head, tail, m);
            return;
        }
        /* field(s) */
        {
            Node *f = mk(N_FIELDDECL), *vh = 0, *vt = 0;
            f->line = line;
            f->flags = mods;
            if (isiface) f->flags |= M_PUBLIC | M_STATIC | M_FINAL;
            f->a = ty;
            for (;;) {
                Node *v = mk(N_VARDECL);
                v->name = name;
                while (cur() == '[' && tk(1) == ']') { I += 2; v->ival++; }
                if (accept('=')) v->a = cur() == '{' ? parse_array_init() : parse_expr();
                append(&vh, &vt, v);
                if (!accept(',')) break;
                name = ident();
            }
            f->b = vh;
            expect(';');
            append(head, tail, f);
        }
    }
}
static Node *parse_class_body(Node *cls)
{
    Node *head = 0, *tail = 0;
    expect('{');
    if (cls->op == 3) {                                      /* enum constants first */
        Node *ch = 0, *ct = 0;
        while (cur() != ';' && cur() != '}') {
            Node *c = mk(N_ENUMCONST);
            while (cur() == '@') skip_annotation();
            c->name = ident();
            if (cur() == '(') c->a = parse_args();
            if (cur() == '{') {
                Node *body = jc_node(N_CLASS, line_now());
                body->op = 1;
                parse_class_body(body);
                c->b = body;
            }
            append(&ch, &ct, c);
            if (!accept(',')) break;
        }
        cls->d = ch;                                          /* enum constants live in d (type params are not allowed on enums) */
        if (!accept(';') && cur() != '}') fail("';' or '}'");
    }
    while (cur() != '}') {
        if (cur() == TK_EOF) { fail("'}'"); break; }
        parse_member(cls, &head, &tail);
    }
    I++;
    cls->c = head;
    return cls;
}
static Node *parse_class_decl(int mods)
{
    Node *c = mk(N_CLASS);
    int k = cur();
    c->flags = mods;
    if (k == '@') { I++; k = KW_INTERFACE; c->op = 4; I++; }
    else I++;
    if (k == KW_CLASS) c->op = 1;
    else if (k == KW_INTERFACE) { if (!c->op) c->op = 2; c->flags |= M_INTERFACE | M_ABSTRACT; }
    else if (k == KW_ENUM) { c->op = 3; c->flags |= M_ENUM; }
    else { fail("class, interface or enum"); return c; }
    c->name = ident();
    if (cur() == '<') c->sym = (void *)parse_tparams();
    if (accept(KW_EXTENDS)) {
        if (c->op == 2) { Node *h = 0, *t = 0; for (;;) { append(&h, &t, parse_type()); if (!accept(',')) break; } c->b = h; }
        else c->a = parse_type();
    }
    if (accept(KW_IMPLEMENTS)) { Node *h = 0, *t = 0; for (;;) { append(&h, &t, parse_type()); if (!accept(',')) break; } c->b = h; }
    parse_class_body(c);
    return c;
}
static char *qualified_name(int *star)
{
    char buf[300];
    int n = 0;
    *star = 0;
    for (;;) {
        char *id = ident();
        int l = (int)strlen(id);
        memcpy(buf + n, id, l); n += l;
        if (cur() == '.') {
            I++;
            if (cur() == '*') { I++; *star = 1; break; }
            buf[n++] = '.';
            continue;
        }
        break;
    }
    buf[n] = 0;
    return jc_strdup(buf);
}
Node *jc_parse(Tok *toks, int ntok, const char *src)
{
    Node *u = jc_node(N_COMPUNIT, 1), *ih = 0, *it = 0, *th = 0, *tt = 0;
    T = toks; NT = ntok; I = 0; SRC = src;
    {
        int q;
        for (q = 0; q < ntok; q++)                              /* `enum` as an identifier in pre-1.5 code */
            if (T[q].kind == KW_ENUM && !(q + 2 < ntok && T[q + 1].kind == TK_IDENT && (T[q + 2].kind == '{' || T[q + 2].kind == KW_IMPLEMENTS))) {
                T[q].kind = TK_IDENT; T[q].text = "enum";
            }
    }
    jc_jmp_armed = 1;
    if (setjmp(jc_jmp)) { jc_jmp_armed = 0; return 0; }
    while (cur() == '@' && tk(1) != KW_INTERFACE) skip_annotation();
    if (cur() == KW_PACKAGE) {
        int star;
        I++;
        u->name = qualified_name(&star);
        expect(';');
    }
    while (cur() == KW_IMPORT) {
        Node *im = mk(N_IMPORT);
        int star;
        I++;
        if (accept(KW_STATIC)) im->flags = 1;
        im->name = qualified_name(&star);
        im->op = (short)star;
        expect(';');
        append(&ih, &it, im);
    }
    while (cur() != TK_EOF) {
        int mods;
        if (accept(';')) continue;
        mods = parse_modifiers();
        append(&th, &tt, parse_class_decl(mods));
    }
    u->a = ih;
    u->b = th;
    jc_jmp_armed = 0;
    return u;
}
