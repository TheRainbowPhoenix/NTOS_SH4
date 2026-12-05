/* jlib2.c: mini regex (String.matches / split) and String.format.  Included at the end of jlib.c.
 * Regex subset: literals, . , [..] with ranges and ^, \d \w \s \D \W \S and escapes, * + ? {n,m} on one atom, | at top level
 * and inside (...) groups (non-capturing semantics).  Backtracking over UTF-16. */

typedef struct Re { const unsigned short *p; int n; } Re;

static int re_atom_end(const unsigned short *p, int n, int i)        /* index just past the atom starting at i; -1 bad */
{
    if (i >= n) return -1;
    if (p[i] == '\\') return i + 2 <= n ? i + 2 : -1;
    if (p[i] == '[') {
        int k = i + 1;
        if (k < n && p[k] == '^') k++;
        if (k < n && p[k] == ']') k++;
        while (k < n && p[k] != ']') { if (p[k] == '\\') k++; k++; }
        return k < n ? k + 1 : -1;
    }
    if (p[i] == '(') {
        int d = 1, k = i + 1;
        while (k < n && d) { if (p[k] == '\\') k++; else if (p[k] == '(') d++; else if (p[k] == ')') d--; k++; }
        return d ? -1 : k;
    }
    return i + 1;
}
static int cls_esc(int e, int c)                                       /* does c match the class escape e; -1 if e is not a class */
{
    int dg = c >= '0' && c <= '9', wd = dg || (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || c == '_', sp = c == ' ' || (c >= 9 && c <= 13);
    switch (e) {
    case 'd': return dg; case 'D': return !dg; case 'w': return wd; case 'W': return !wd; case 's': return sp; case 'S': return !sp;
    }
    return -1;
}
static int esc_char(int e) { return e == 'n' ? '\n' : e == 't' ? '\t' : e == 'r' ? '\r' : e == 'f' ? '\f' : e; }
static int atom_match(const unsigned short *p, int n, int i, int e, int c)   /* single-char atoms p[i..e) */
{
    (void)n;
    if (p[i] == '.') return c != '\n';
    if (p[i] == '\\') { int r = cls_esc(p[i + 1], c); return r >= 0 ? r : c == esc_char(p[i + 1]); }
    if (p[i] == '[') {
        int k = i + 1, neg = 0, ok = 0;
        if (p[k] == '^') { neg = 1; k++; }
        for (; k < e - 1; k++) {
            int lo = p[k];
            if (lo == '\\') {
                int r = cls_esc(p[k + 1], c);
                k++;
                if (r >= 0) { if (r) ok = 1; continue; }
                lo = esc_char(p[k]);
            }
            if (k + 2 < e - 1 && p[k + 1] == '-') {
                int hi = p[k + 2];
                if (hi == '\\' && k + 3 < e - 1) { hi = esc_char(p[k + 3]); k++; }
                if (c >= lo && c <= hi) ok = 1;
                k += 2;
            } else if (c == lo) ok = 1;
        }
        return ok != neg;
    }
    return c == p[i];
}
static int re_m(const unsigned short *p, int pn, const unsigned short *s, int sn, int si, int *endp);
/* match alternatives p[0..pn) at s[si..]; on success *endp is the end.  Greedy with backtracking via the continuation = rest of pattern. */
static int re_seq(const unsigned short *p, int pn, int pi, const unsigned short *s, int sn, int si, int *endp, const unsigned short *rest, int restn, int depth)
{
    int e, q, mn, mx, cnt, k, save[1];
    (void)save;
    if (depth > 4000) return 0;
    if (pi >= pn) {
        if (restn > 0) return re_seq(rest, restn, 0, s, sn, si, endp, 0, 0, depth + 1);
        *endp = si;
        return 1;
    }
    e = re_atom_end(p, pn, pi);
    if (e < 0) return 0;
    q = e;
    mn = mx = 1;
    if (q < pn) {
        if (p[q] == '*') { mn = 0; mx = 1 << 30; q++; }
        else if (p[q] == '+') { mn = 1; mx = 1 << 30; q++; }
        else if (p[q] == '?') { mn = 0; mx = 1; q++; }
        else if (p[q] == '{') {
            int k2 = q + 1, a = 0, b;
            while (k2 < pn && p[k2] >= '0' && p[k2] <= '9') a = a * 10 + p[k2++] - '0';
            b = a;
            if (k2 < pn && p[k2] == ',') { k2++; if (k2 < pn && p[k2] >= '0' && p[k2] <= '9') { b = 0; while (k2 < pn && p[k2] >= '0' && p[k2] <= '9') b = b * 10 + p[k2++] - '0'; } else b = 1 << 30; }
            if (k2 < pn && p[k2] == '}') { mn = a; mx = b; q = k2 + 1; }
        }
    }
    if (p[pi] == '(') {                                 /* group: recurse with the remainder as the continuation (single repetition only) */
        int inner = pi + 1, ilen = e - 1 - inner, k2, d = 0, st = inner, a;
        (void)mn; (void)mx;
        /* try each alternative of the group followed by the rest */
        for (k2 = inner; k2 <= inner + ilen; k2++) {
            if (k2 == inner + ilen || (p[k2] == '|' && d == 0)) {
                int tmp = 0;
                unsigned short *buf = (unsigned short *)malloc((ilen + (pn - q) + 2) * 2);
                int bl = 0;
                if (!buf) return 0;
                memcpy(buf, p + st, (k2 - st) * 2); bl = k2 - st;
                memcpy(buf + bl, p + q, (pn - q) * 2); bl += pn - q;
                a = re_seq(buf, bl, 0, s, sn, si, endp, rest, restn, depth + 1);
                (void)tmp;
                free(buf);
                if (a) return 1;
                st = k2 + 1;
            } else if (p[k2] == '\\') k2++;
            else if (p[k2] == '(') d++;
            else if (p[k2] == ')') d--;
        }
        return 0;
    }
    cnt = 0;
    while (cnt < mx && si + cnt < sn && atom_match(p, pn, pi, e, s[si + cnt])) cnt++;
    if (cnt < mn) return 0;
    for (k = cnt; k >= mn; k--)
        if (re_seq(p, pn, q, s, sn, si + k, endp, rest, restn, depth + 1)) return 1;
    return 0;
}
/* top-level alternation */
static int re_m(const unsigned short *p, int pn, const unsigned short *s, int sn, int si, int *endp)
{
    int i = 0, st = 0, d = 0, cls = 0;
    for (i = 0; i <= pn; i++) {
        if (i == pn || (p[i] == '|' && d == 0 && !cls)) {
            if (re_seq(p + st, i - st, 0, s, sn, si, endp, 0, 0, 0)) return 1;
            st = i + 1;
        } else if (p[i] == '\\') i++;
        else if (p[i] == '[') cls = 1;
        else if (p[i] == ']') cls = 0;
        else if (!cls && p[i] == '(') d++;
        else if (!cls && p[i] == ')') d--;
    }
    return 0;
}
static void n_str_matches(JVM *vm, int *a)
{
    int end = 0, m;
    unsigned short *p, *s;
    int pn, sn;
    if (!OBJ(a[1])) { vm_throw(vm, "java/lang/NullPointerException", 0); return; }
    p = SCH(a[1]); pn = SLEN(a[1]); s = SCH(a[0]); sn = SLEN(a[0]);
    /* full match: wrap as (pattern) followed by end check by trying every end via anchored sequence */
    {
        unsigned short *w = (unsigned short *)malloc((pn + 4) * 2);
        int i, ok = 0;
        w[0] = '(';
        memcpy(w + 1, p, pn * 2);
        w[pn + 1] = ')';
        (void)m; (void)end; (void)i;
        /* re_seq finishes with endp: need endp == sn; emulate by matching and rejecting shorter ends via a sentinel loop */
        {
            int e2;
            for (e2 = 0; e2 <= 0; e2++) {
                /* try matching with the requirement that the whole string is consumed: add an end-anchor atom '$' handled below */
                unsigned short *w2 = (unsigned short *)malloc((pn + 8) * 2);
                int endp = -1;
                memcpy(w2, w, (pn + 2) * 2);
                w2[pn + 2] = 0xFFFF;                    /* end-of-input sentinel atom, matched only at sn */
                /* implement by extending the subject with the sentinel */
                {
                    unsigned short *s2 = (unsigned short *)malloc((sn + 2) * 2);
                    memcpy(s2, s, sn * 2);
                    s2[sn] = 0xFFFF;
                    ok = re_m(w2, pn + 3, s2, sn + 1, 0, &endp);
                    free(s2);
                }
                free(w2);
            }
        }
        free(w);
        a[0] = ok;
    }
}
static void n_str_split(JVM *vm, int *a)
{
    unsigned short *p, *s;
    int pn, sn, i = 0, last = 0, cnt = 0, cap = 8, arr, k;
    int *pos;
    int literal = 1;
    if (!OBJ(a[1])) { vm_throw(vm, "java/lang/NullPointerException", 0); return; }
    p = SCH(a[1]); pn = SLEN(a[1]); s = SCH(a[0]); sn = SLEN(a[0]);
    for (k = 0; k < pn; k++) if (strchr(".$|()[{^?*+\\", p[k] < 128 ? p[k] : 'a') && p[k] < 128) literal = 0;
    if (pn == 2 && p[0] == '\\' && !((p[1] >= '0' && p[1] <= '9') || (p[1] >= 'a' && p[1] <= 'z') || (p[1] >= 'A' && p[1] <= 'Z'))) literal = 2;
    pos = (int *)malloc(cap * 2 * sizeof(int));
    while (i < sn) {
        int e = -1;
        if (literal == 1 && pn > 0) { if (i + pn <= sn && memcmp(s + i, p, pn * 2) == 0) e = i + pn; }
        else if (literal == 2) { if (s[i] == p[1]) e = i + 1; }
        else if (!re_m(p, pn, s, sn, i, &e)) e = -1;
        if (e >= 0 && (e > i)) {
            if (!(i == 0 && e > 0 && 0)) {
                if (cnt >= cap) { cap *= 2; pos = (int *)realloc(pos, cap * 2 * sizeof(int)); }
                if (!(i == 0 && 0)) { pos[cnt * 2] = last; pos[cnt * 2 + 1] = i; cnt++; }
            }
            last = e;
            i = e;
        } else i++;
    }
    if (cnt >= cap) { cap *= 2; pos = (int *)realloc(pos, cap * 2 * sizeof(int)); }
    pos[cnt * 2] = last; pos[cnt * 2 + 1] = sn; cnt++;
    if (cnt == 1 && pos[0] == 0 && pos[1] == sn) { /* no match: the original string */ }
    /* a leading empty string is kept only when the match at 0 had nonzero width: Java drops it for zero-width; ours is nonzero so keep.
       trailing empty strings are removed */
    while (cnt > 0 && pos[cnt * 2 - 2] == pos[cnt * 2 - 1] && cnt > 0) cnt--;
    if (cnt == 0 && sn == 0) { cnt = 1; pos[0] = pos[1] = 0; }
    arr = vm_new_array(vm, vm_array_class(vm, "[Ljava/lang/String;"), cnt);
    if (!arr) { free(pos); return; }
    vm_pin(vm, arr);
    for (k = 0; k < cnt; k++) {
        unsigned short *ss = SCH(a[0]);
        int sh = new_chars(vm, ss + pos[k * 2], pos[k * 2 + 1] - pos[k * 2]);
        if (!sh) { vm_unpin(vm, 1); free(pos); return; }
        OBJ(arr)->d[k] = sh;
    }
    vm_unpin(vm, 1);
    free(pos);
    a[0] = arr;
}

/* ---- String.format: %d %s %c %b %x %X %o %f %e %n %% with flags - 0 + space , width .precision ---- */
static void pad_out(char *dst, int *k, const char *t, int width, int left, int zero)
{
    int n = (int)strlen(t), i, padn = width > n ? width - n : 0;
    if (left) { memcpy(dst + *k, t, n); *k += n; for (i = 0; i < padn; i++) dst[(*k)++] = ' '; }
    else if (zero) {
        int sign = (t[0] == '-' || t[0] == '+');
        if (sign) dst[(*k)++] = t[0];
        for (i = 0; i < padn; i++) dst[(*k)++] = '0';
        memcpy(dst + *k, t + sign, n - sign); *k += n - sign;
    } else { for (i = 0; i < padn; i++) dst[(*k)++] = ' '; memcpy(dst + *k, t, n); *k += n; }
}
static void n_str_format(JVM *vm, int *a)
{
    char *f, *out;
    int arr = a[1], ai = 0, k = 0, i, cap;
    f = OBJ(a[0]) ? jstr(vm, a[0]) : 0;
    if (!f) { vm_throw(vm, "java/lang/NullPointerException", 0); return; }
    cap = (int)strlen(f) * 2 + 1024;
    out = (char *)malloc(cap);
    for (i = 0; f[i]; i++) {
        int left = 0, zero = 0, plus = 0, space = 0, comma = 0, width = 0, prec = -1;
        char conv, t[400];
        const char *tp = t;
        if (k + 600 > cap) { cap = cap * 2 + 600; out = (char *)realloc(out, cap); }
        if (f[i] != '%') { out[k++] = f[i]; continue; }
        i++;
        for (;; i++) {
            if (f[i] == '-') left = 1; else if (f[i] == '0') zero = 1; else if (f[i] == '+') plus = 1; else if (f[i] == ' ') space = 1; else if (f[i] == ',') comma = 1; else break;
        }
        while (f[i] >= '0' && f[i] <= '9') width = width * 10 + f[i++] - '0';
        if (f[i] == '.') { i++; prec = 0; while (f[i] >= '0' && f[i] <= '9') prec = prec * 10 + f[i++] - '0'; }
        conv = f[i];
        if (!conv) { vm_throw(vm, "java/util/UnknownFormatConversionException", "%"); goto fail; }
        if (conv == '%') { out[k++] = '%'; continue; }
        if (conv == 'n') { out[k++] = '\n'; continue; }
        if (!OBJ(arr) || ai >= OBJ(arr)->len) { vm_throw(vm, "java/util/MissingFormatArgumentException", "Format specifier missing argument"); goto fail; }
        {
            int ah = OBJ(arr)->d[ai++];
            Obj *o = OBJ(ah);
            const char *cn = o ? o->cls->name : "";
            t[0] = 0;
            if (conv == 'd') {
                if (!o) strcpy(t, "null");
                else if (!strcmp(cn, "java/lang/Long")) { int l[2]; l[0] = o->d[0]; l[1] = o->d[1]; fmt_long(t, l); }
                else if (!strcmp(cn, "java/lang/Integer") || !strcmp(cn, "java/lang/Short") || !strcmp(cn, "java/lang/Byte")) fmt_int(t, o->d[0]);
                else { vm_throw(vm, "java/util/IllegalFormatConversionException", "d != wrong type"); goto fail; }
                if (comma && t[0]) {
                    char u[400]; int n = (int)strlen(t), s0 = t[0] == '-', j, m = 0;
                    for (j = 0; j < n; j++) { if (j >= s0 && j > s0 && (n - j) % 3 == 0) u[m++] = ','; u[m++] = t[j]; }
                    u[m] = 0; strcpy(t, u);
                }
                if (plus && t[0] != '-' && o) { memmove(t + 1, t, strlen(t) + 1); t[0] = '+'; }
                else if (space && t[0] != '-' && o) { memmove(t + 1, t, strlen(t) + 1); t[0] = ' '; }
            } else if (conv == 'x' || conv == 'X' || conv == 'o') {
                int sh = conv == 'o' ? 3 : 4;
                if (!o) strcpy(t, "null");
                else if (!strcmp(cn, "java/lang/Long")) {
                    if (o->d[0]) { char lo[12]; int n = fmt_radix(t, (unsigned)o->d[0], sh), p; fmt_radix(lo, (unsigned)o->d[1], sh); for (p = (int)strlen(lo); p < (sh == 4 ? 8 : 11); p++) t[n++] = '0'; strcpy(t + n, lo); }
                    else fmt_radix(t, (unsigned)o->d[1], sh);
                } else fmt_radix(t, (unsigned)o->d[0], sh);
                if (conv == 'X') { int j; for (j = 0; t[j]; j++) if (t[j] >= 'a' && t[j] <= 'f') t[j] -= 32; }
            } else if (conv == 'c') {
                unsigned short c = o ? (unsigned short)o->d[0] : 0;
                if (!o) strcpy(t, "null"); else { t[0] = (char)c; t[1] = 0; if (c >= 128) { t[0] = (char)(0xC0 | (c >> 6)); t[1] = (char)(0x80 | (c & 63)); t[2] = 0; } }
            } else if (conv == 'b' || conv == 'B') {
                strcpy(t, !o ? "false" : (!strcmp(cn, "java/lang/Boolean") ? (o->d[0] ? "true" : "false") : "true"));
            } else if (conv == 's' || conv == 'S') {
                int s = obj_to_string(vm, ah);
                char *u;
                if (!s) goto fail;
                u = jstr(vm, s);
                if (prec >= 0 && (int)strlen(u) > prec) u[prec] = 0;
                if (conv == 'S') { int j; for (j = 0; u[j]; j++) if (u[j] >= 'a' && u[j] <= 'z') u[j] -= 32; }
                tp = u;
                pad_out(out, &k, u, width, left, 0);
                free(u);
                continue;
            } else if (conv == 'f' || conv == 'e' || conv == 'E') {
                int dv[2];
                if (!o) { strcpy(t, "null"); }
                else {
                    int isf = 0;
                    if (!strcmp(cn, "java/lang/Double")) { dv[0] = o->d[0]; dv[1] = o->d[1]; }
                    else if (!strcmp(cn, "java/lang/Float")) { dv[0] = o->d[0]; dv[1] = 0; isf = 1; }
                    else { vm_throw(vm, "java/util/IllegalFormatConversionException", "f != wrong type"); goto fail; }
                    if (prec < 0) prec = 6;
                    if (prec > 60) prec = 60;
                    if (conv == 'f') fmt_fixed(dv, isf, prec, t); else fmt_sci(dv, isf, prec, conv == 'E', t);
                    if (comma && conv == 'f' && t[0] != 'N' && t[0] != 'I') {
                        char u[400]; int n2 = strchr(t, 46) ? (int)(strchr(t, 46) - t) : (int)strlen(t), s0 = t[0] == '-', j, m = 0;
                        for (j = 0; j < n2; j++) { if (j > s0 && (n2 - j) % 3 == 0) u[m++] = ','; u[m++] = t[j]; }
                        strcpy(u + m, t + n2); strcpy(t, u);
                    }
                    if (plus && t[0] != '-') { memmove(t + 1, t, strlen(t) + 1); t[0] = '+'; }
                }
            } else { vm_throw(vm, "java/util/UnknownFormatConversionException", "bad conversion"); goto fail; }
            pad_out(out, &k, tp, width, left, zero && conv != 's' && o);
        }
    }
    out[k] = 0;
    free(f);
    a[0] = vm_new_string(vm, out);
    free(out);
    return;
fail:
    free(f);
    free(out);
}
