/* jlib4.c - reflection (java.lang.reflect.Ref), String regex hooks, java.lang.Process, networking.
   #included by jlib.c after jlib3.c; relies on helpers defined earlier in jlib.c. */

/* ---------------------------------------------------------------- calling Java from natives */
static int call_static(JVM *vm, const char *cls, const char *name, const char *desc, int *args, int nargs)
{
    JClass *c = K(vm, cls);
    JMethod *m;
    if (!c) return 0;
    if (!vm_ensure_init(vm, c)) return 0;
    m = vm_find_declared(c, name, desc);
    if (!m) { vm_throw(vm, "java/lang/NoSuchMethodError", name); return 0; }
    return vm_call(vm, m, args, nargs);
}

/* ---------------------------------------------------------------- String regex hooks (the engine is java.util.regex) */
static void n_str_replaceall(JVM *vm, int *a)
{
    int args[3];
    if (!OBJ(a[1]) || !OBJ(a[2])) { vm_throw(vm, "java/lang/NullPointerException", 0); return; }
    args[0] = a[1]; args[1] = a[0]; args[2] = a[2];
    if (call_static(vm, "java/util/regex/Pattern", "replaceAll0", "(Ljava/lang/String;Ljava/lang/String;Ljava/lang/String;)Ljava/lang/String;", args, 3)) a[0] = args[0];
}
static void n_str_replacefirst(JVM *vm, int *a)
{
    int args[3];
    if (!OBJ(a[1]) || !OBJ(a[2])) { vm_throw(vm, "java/lang/NullPointerException", 0); return; }
    args[0] = a[1]; args[1] = a[0]; args[2] = a[2];
    if (call_static(vm, "java/util/regex/Pattern", "replaceFirst0", "(Ljava/lang/String;Ljava/lang/String;Ljava/lang/String;)Ljava/lang/String;", args, 3)) a[0] = args[0];
}
static void n_str_split2(JVM *vm, int *a)
{
    int args[3];
    if (!OBJ(a[1])) { vm_throw(vm, "java/lang/NullPointerException", 0); return; }
    args[0] = a[1]; args[1] = a[0]; args[2] = a[2];
    if (call_static(vm, "java/util/regex/Pattern", "split0", "(Ljava/lang/String;Ljava/lang/String;I)[Ljava/lang/String;", args, 3)) a[0] = args[0];
}
static void n_str_matches_re(JVM *vm, int *a)
{
    int args[2];
    if (!OBJ(a[1])) { vm_throw(vm, "java/lang/NullPointerException", 0); return; }
    args[0] = a[1]; args[1] = a[0];
    if (call_static(vm, "java/util/regex/Pattern", "matches0", "(Ljava/lang/String;Ljava/lang/String;)Z", args, 2)) a[0] = args[0];
}
static void n_str_split_re(JVM *vm, int *a) { a[2] = 0; n_str_split2(vm, a); }
static void n_str_repeat(JVM *vm, int *a)
{
    int n = a[1], len = SLEN(a[0]), i;
    unsigned short *out, *s = SCH(a[0]);
    if (n < 0) { vm_throw(vm, "java/lang/IllegalArgumentException", "count is negative"); return; }
    if ((long)n * len > 0x1000000L) { vm_throw(vm, "java/lang/OutOfMemoryError", "Repeated string too large"); return; }
    out = (unsigned short *)malloc((size_t)(n * len + 1) * 2);
    if (!out) { vm_throw(vm, "java/lang/OutOfMemoryError", "Java heap space"); return; }
    for (i = 0; i < n; i++) memcpy(out + i * len, s, (size_t)len * 2);
    a[0] = new_chars(vm, out, n * len);
    free(out);
}
static int is_ws(unsigned short c) { return c == ' ' || (c >= 9 && c <= 13) || (c >= 0x1c && c <= 0x1f); }
static void strip_impl(JVM *vm, int *a, int lead, int trail)
{
    unsigned short *s = SCH(a[0]);
    int b = 0, e = SLEN(a[0]);
    if (lead) while (b < e && is_ws(s[b])) b++;
    if (trail) while (e > b && is_ws(s[e - 1])) e--;
    a[0] = new_chars(vm, s + b, e - b);
}
static void n_str_strip(JVM *vm, int *a) { strip_impl(vm, a, 1, 1); }
static void n_str_stripl(JVM *vm, int *a) { strip_impl(vm, a, 1, 0); }
static void n_str_stript(JVM *vm, int *a) { strip_impl(vm, a, 0, 1); }
static void n_str_isblank(JVM *vm, int *a)
{
    unsigned short *s = SCH(a[0]);
    int i, n = SLEN(a[0]), r = 1;
    for (i = 0; i < n; i++) if (!is_ws(s[i])) { r = 0; break; }
    a[0] = r;
}
static void n_str_region(JVM *vm, int *a)           /* regionMatches(int,String,int,int) */
{
    int to = a[1], oo = a[3], len = a[4], i;
    unsigned short *s, *o;
    if (!OBJ(a[2])) { vm_throw(vm, "java/lang/NullPointerException", 0); return; }
    s = SCH(a[0]); o = SCH(a[2]);
    if (to < 0 || oo < 0 || (long)to + len > SLEN(a[0]) || (long)oo + len > SLEN(a[2])) { a[0] = 0; return; }
    for (i = 0; i < len; i++) if (s[to + i] != o[oo + i]) { a[0] = 0; return; }
    a[0] = 1;
}
static void n_str_region_ic(JVM *vm, int *a)        /* regionMatches(boolean,int,String,int,int) */
{
    int ic = a[1], to = a[2], oo = a[4], len = a[5], i;
    unsigned short *s, *o;
    if (!OBJ(a[3])) { vm_throw(vm, "java/lang/NullPointerException", 0); return; }
    s = SCH(a[0]); o = SCH(a[3]);
    if (to < 0 || oo < 0 || (long)to + len > SLEN(a[0]) || (long)oo + len > SLEN(a[3])) { a[0] = 0; return; }
    for (i = 0; i < len; i++) {
        unsigned short x = s[to + i], y = o[oo + i];
        if (x == y) continue;
        if (ic) {
            if (x >= 'A' && x <= 'Z') x += 32;
            if (y >= 'A' && y <= 'Z') y += 32;
            if (x == y) continue;
        }
        a[0] = 0; return;
    }
    a[0] = 1;
}
static void n_str_codepoint(JVM *vm, int *a)
{
    int i = a[1], n = SLEN(a[0]);
    unsigned short *s = SCH(a[0]);
    if (i < 0 || i >= n) { vm_throw(vm, "java/lang/StringIndexOutOfBoundsException", 0); return; }
    if (s[i] >= 0xD800 && s[i] < 0xDC00 && i + 1 < n && s[i + 1] >= 0xDC00 && s[i + 1] < 0xE000) a[0] = 0x10000 + ((s[i] - 0xD800) << 10) + (s[i + 1] - 0xDC00);
    else a[0] = s[i];
}

/* ---------------------------------------------------------------- reflection */
static JMethod *member_method(JClass *c, int kind, int idx)         /* kind 1: methods, 2: constructors */
{
    int i, n = 0;
    for (i = 0; i < c->nmethods; i++) {
        JMethod *m = &c->methods[i];
        int ctor = !strcmp(m->name, "<init>");
        if (m->name[0] == '<' && !ctor) continue;
        if ((kind == 2) != ctor) continue;
        if (kind == 1 && (m->flags & 0x1000)) continue;              /* synthetic */
        if (n++ == idx) return m;
    }
    return 0;
}
static int member_count(JClass *c, int kind)
{
    int i, n = 0;
    if (kind == 0) return c->nfields;
    for (i = 0; i < c->nmethods; i++) {
        JMethod *m = &c->methods[i];
        int ctor = !strcmp(m->name, "<init>");
        if (m->name[0] == '<' && !ctor) continue;
        if ((kind == 2) != ctor) continue;
        if (kind == 1 && (m->flags & 0x1000)) continue;
        n++;
    }
    return n;
}
static JClass *prim_class(JVM *vm, int ch)
{
    static const char *names[] = { "B", "byte", "C", "char", "D", "double", "F", "float", "I", "int", "J", "long", "S", "short", "Z", "boolean", "V", "void", 0 };
    int i;
    for (i = 0; names[i]; i += 2) if (names[i][0] == ch) {
        JClass *c = vm_loaded(vm, names[i + 1]);
        if (c) return c;
        c = vm_new_class(vm, names[i + 1]);
        if (!c) return 0;
        c->state = 3;
        c->flags = ACC_PUBLIC | ACC_FINAL | ACC_ABSTRACT;
        c->etype = ch;
        c->slotref = (char *)calloc(1, 4);
        return c;
    }
    return 0;
}
static int is_prim_class(JClass *c) { return c && c->etype && c->name[0] != '[' && !c->super && c->flags & ACC_ABSTRACT && !c->data; }
static JClass *class_for_desc(JVM *vm, const char *d)
{
    if (d[0] == 'L') {
        char n[300];
        int len = (int)strlen(d) - 2;
        if (len <= 0 || len >= 299) return 0;
        memcpy(n, d + 1, len); n[len] = 0;
        return vm_find_class(vm, n);
    }
    if (d[0] == '[') return vm_find_class(vm, d);
    return prim_class(vm, d[0]);
}
static void rf_count(JVM *vm, int *a) { JClass *c = mirror_class(vm, a[0]); a[0] = c ? member_count(c, a[1]) : 0; }
static void rf_name(JVM *vm, int *a)
{
    JClass *c = mirror_class(vm, a[0]);
    int kind = a[1], idx = a[2];
    if (kind == 0) { if (idx < 0 || idx >= c->nfields) { vm_throw(vm, "java/lang/IndexOutOfBoundsException", 0); return; } ret_str(vm, a, c->fields[idx].name); }
    else { JMethod *m = member_method(c, kind, idx); if (!m) { vm_throw(vm, "java/lang/IndexOutOfBoundsException", 0); return; } ret_str(vm, a, m->name); }
}
static void rf_desc(JVM *vm, int *a)
{
    JClass *c = mirror_class(vm, a[0]);
    int kind = a[1], idx = a[2];
    if (kind == 0) { if (idx < 0 || idx >= c->nfields) { vm_throw(vm, "java/lang/IndexOutOfBoundsException", 0); return; } ret_str(vm, a, c->fields[idx].desc); }
    else { JMethod *m = member_method(c, kind, idx); if (!m) { vm_throw(vm, "java/lang/IndexOutOfBoundsException", 0); return; } ret_str(vm, a, m->desc); }
}
static void rf_flags(JVM *vm, int *a)
{
    JClass *c = mirror_class(vm, a[0]);
    int kind = a[1], idx = a[2];
    if (kind == 0) { if (idx < 0 || idx >= c->nfields) { vm_throw(vm, "java/lang/IndexOutOfBoundsException", 0); return; } a[0] = c->fields[idx].flags; }
    else { JMethod *m = member_method(c, kind, idx); if (!m) { vm_throw(vm, "java/lang/IndexOutOfBoundsException", 0); return; } a[0] = m->flags; }
}

/* value conversion between boxed objects and argument slots */
static int box_kind(JVM *vm, int h)                    /* the primitive a box holds: B C D F I J S Z, 0 if h is no box */
{
    Obj *o = OBJ(h);
    const char *n;
    if (!o || o->len >= 0) return 0;
    n = o->cls->name;
    if (strncmp(n, "java/lang/", 10)) return 0;
    n += 10;
    if (!strcmp(n, "Integer")) return 'I';
    if (!strcmp(n, "Long")) return 'J';
    if (!strcmp(n, "Double")) return 'D';
    if (!strcmp(n, "Float")) return 'F';
    if (!strcmp(n, "Short")) return 'S';
    if (!strcmp(n, "Byte")) return 'B';
    if (!strcmp(n, "Character")) return 'C';
    if (!strcmp(n, "Boolean")) return 'Z';
    return 0;
}
/* unbox h to a slot pair for the wanted primitive (with widening); 0 if not convertible */
static int unbox(JVM *vm, int want, int h, int *out)
{
    int k = box_kind(vm, h), *d, v[2];
    if (!k) return 0;
    d = OBJ(h)->d;
    if (k == want) { out[0] = d[0]; out[1] = (k == 'J' || k == 'D') ? d[1] : 0; return 1; }
    if (k == 'Z' || want == 'Z') return 0;
    if (k == 'D') return 0;
    if (k == 'F') { if (want != 'D') return 0; d_fromfloat(out, d[0]); return 1; }
    /* an integral source */
    if (k == 'J') {
        if (want == 'F') { f_fromlong(d, v); out[0] = v[0]; out[1] = 0; return 1; }
        if (want == 'D') { d_fromlong(out, d); return 1; }
        return 0;
    }
    if (k == 'C' && (want == 'B' || want == 'S')) return 0;
    if (k == 'S' && (want == 'B' || want == 'C')) return 0;
    if (k == 'B' && want == 'C') return 0;
    if (want == 'I' || want == 'S' || want == 'B' || want == 'C') { out[0] = d[0]; out[1] = 0; return want == 'I' || k == 'B' || k == 'S' || k == 'C' || 1; }
    if (want == 'J') { l_fromint(out, d[0]); return 1; }
    if (want == 'F') { out[0] = f_fromint(d[0]); out[1] = 0; return 1; }
    if (want == 'D') { d_fromint(out, d[0]); return 1; }
    return 0;
}
static const char *box_class_for(int ch)
{
    switch (ch) {
    case 'I': return "java/lang/Integer"; case 'J': return "java/lang/Long"; case 'D': return "java/lang/Double"; case 'F': return "java/lang/Float";
    case 'S': return "java/lang/Short"; case 'B': return "java/lang/Byte"; case 'C': return "java/lang/Character"; case 'Z': return "java/lang/Boolean";
    }
    return 0;
}
static int box_value(JVM *vm, int ch, const int *v)   /* handle (0 for V or on error with exception) */
{
    if (ch == 'V') return 0;
    if (ch == 'L' || ch == '[') return v[0];
    return box(vm, box_class_for(ch), v[0], v[1], ch == 'J' || ch == 'D');
}
static const char *skip_type(const char *d)
{
    while (*d == '[') d++;
    if (*d == 'L') { while (*d && *d != ';') d++; }
    return *d ? d + 1 : d;
}
static int is_assignable(JVM *vm, int obj, const char *desc)
{
    Obj *o = OBJ(obj);
    JClass *c;
    if (!o) return 1;
    {
        char t[300];
        int n = (int)(skip_type(desc) - desc);
        if (n <= 0 || n >= 299) return 0;
        memcpy(t, desc, n); t[n] = 0;
        c = class_for_desc(vm, t);
    }
    if (!c) { vm->exc = 0; return 0; }
    return vm_is_subclass(o->cls, c);
}
static void iae(JVM *vm, const char *m) { vm_throw(vm, "java/lang/IllegalArgumentException", m); }
/* fill argument slots for a call from an Object[]; returns 0 with an exception pending */
static int load_args(JVM *vm, JMethod *m, int arr, int *slots, int *np)
{
    const char *d = m->desc + 1;
    int k = 0, n = 0;
    Obj *ao = OBJ(arr);
    int want = 0;
    { const char *p = d; while (*p != ')') { want++; p = skip_type(p); } }
    if ((ao ? ao->len : 0) != want) { iae(vm, "wrong number of arguments"); return 0; }
    while (*d != ')') {
        int ch = *d, v[2];
        int h = ao->d[k];
        if (ch == 'L' || ch == '[') {
            if (!is_assignable(vm, h, d)) { iae(vm, "argument type mismatch"); return 0; }
            slots[n++] = h;
        } else {
            if (!unbox(vm, ch, h, v)) { iae(vm, "argument type mismatch"); return 0; }
            slots[n++] = v[0];
            if (ch == 'J' || ch == 'D') slots[n++] = v[1];
        }
        d = skip_type(d); k++;
    }
    *np = n;
    return 1;
}
static void wrap_target(JVM *vm)
{
    int e = vm->exc, w, args[3];
    JClass *c;
    JMethod *m;
    if (!e) return;
    vm->exc = 0;
    vm_pin(vm, e);
    c = K(vm, "java/lang/reflect/InvocationTargetException");
    if (!c || !vm_ensure_init(vm, c)) { vm_unpin(vm, 1); vm->exc = e; return; }
    m = vm_find_declared(c, "<init>", "(Ljava/lang/Throwable;)V");
    w = vm_new_object(vm, c);
    if (!w || !m) { vm_unpin(vm, 1); vm->exc = e; return; }
    vm_pin(vm, w);
    args[0] = w; args[1] = e;
    if (vm_call(vm, m, args, 2)) { vm_unpin(vm, 2); vm->exc = w; return; }
    vm_unpin(vm, 2);
}
static void rf_invoke(JVM *vm, int *a)           /* (Class, idx, target, Object[]) */
{
    JClass *c = mirror_class(vm, a[0]);
    JMethod *m = member_method(c, 1, a[1]), *tm;
    int slots[80], n = 0, np, tgt = a[2], i, ret[2];
    const char *rd;
    if (!m) { vm_throw(vm, "java/lang/NoSuchMethodError", 0); return; }
    if (m->nargs > 78) { iae(vm, "too many arguments"); return; }
    tm = m;
    if (!(m->flags & ACC_STATIC)) {
        Obj *o = OBJ(tgt);
        if (!o) { vm_throw(vm, "java/lang/NullPointerException", 0); return; }
        if (!vm_is_subclass(o->cls, c)) { iae(vm, "object is not an instance of declaring class"); return; }
        slots[n++] = tgt;
        if (!(m->flags & ACC_PRIVATE)) { JMethod *v = vm_find_method(o->cls, m->name, m->desc); if (v) tm = v; }
    } else if (!vm_ensure_init(vm, c)) return;
    if (!load_args(vm, m, a[3], slots + n, &np)) return;
    n += np;
    for (i = n; i < 80; i++) slots[i] = 0;
    if (!vm_call(vm, tm, slots, n)) { wrap_target(vm); return; }
    rd = strchr(m->desc, ')') + 1;
    ret[0] = slots[0]; ret[1] = slots[1];
    if (*rd == 'V') { a[0] = 0; return; }
    if (*rd == 'L' || *rd == '[') { a[0] = ret[0]; return; }
    a[0] = box_value(vm, *rd, ret);
}
static void rf_construct(JVM *vm, int *a)        /* (Class, idx, Object[]) */
{
    JClass *c = mirror_class(vm, a[0]);
    JMethod *m = member_method(c, 2, a[1]);
    int slots[80], np, obj, i;
    if (!m) { vm_throw(vm, "java/lang/NoSuchMethodError", 0); return; }
    if (m->nargs > 78) { iae(vm, "too many arguments"); return; }
    if (!vm_ensure_init(vm, c)) return;
    obj = vm_new_object(vm, c);
    if (!obj) return;
    vm_pin(vm, obj);
    slots[0] = obj;
    if (!load_args(vm, m, a[2], slots + 1, &np)) { vm_unpin(vm, 1); return; }
    for (i = np + 1; i < 80; i++) slots[i] = 0;
    if (!vm_call(vm, m, slots, np + 1)) { vm_unpin(vm, 1); wrap_target(vm); return; }
    vm_unpin(vm, 1);
    a[0] = obj;
}
static void rf_get(JVM *vm, int *a)              /* (Class, idx, target) */
{
    JClass *c = mirror_class(vm, a[0]);
    JField *f;
    int v[2], *slot;
    if (a[1] < 0 || a[1] >= c->nfields) { vm_throw(vm, "java/lang/IndexOutOfBoundsException", 0); return; }
    f = &c->fields[a[1]];
    if (f->flags & ACC_STATIC) { if (!vm_ensure_init(vm, c)) return; slot = &c->statics[f->slot]; }
    else {
        Obj *o = OBJ(a[2]);
        if (!o) { vm_throw(vm, "java/lang/NullPointerException", 0); return; }
        if (!vm_is_subclass(o->cls, c)) { iae(vm, "object is not an instance of declaring class"); return; }
        slot = &o->d[f->slot];
    }
    v[0] = slot[0]; v[1] = f->wide ? slot[1] : 0;
    a[0] = box_value(vm, f->desc[0], v);
}
static void rf_set(JVM *vm, int *a)              /* (Class, idx, target, value) */
{
    JClass *c = mirror_class(vm, a[0]);
    JField *f;
    int v[2], *slot;
    if (a[1] < 0 || a[1] >= c->nfields) { vm_throw(vm, "java/lang/IndexOutOfBoundsException", 0); return; }
    f = &c->fields[a[1]];
    if ((f->flags & ACC_FINAL) && !(f->flags & ACC_STATIC) == 0) { vm_throw(vm, "java/lang/IllegalAccessException", "Can not set static final field"); return; }
    if (f->flags & ACC_STATIC) { if (!vm_ensure_init(vm, c)) return; slot = &c->statics[f->slot]; }
    else {
        Obj *o = OBJ(a[2]);
        if (!o) { vm_throw(vm, "java/lang/NullPointerException", 0); return; }
        if (!vm_is_subclass(o->cls, c)) { iae(vm, "object is not an instance of declaring class"); return; }
        slot = &o->d[f->slot];
    }
    if (f->desc[0] == 'L' || f->desc[0] == '[') {
        if (!is_assignable(vm, a[3], f->desc)) { iae(vm, "Can not set field to this type"); return; }
        slot[0] = a[3];
    } else {
        if (!unbox(vm, f->desc[0], a[3], v)) { iae(vm, "Can not set primitive field to this type"); return; }
        slot[0] = v[0];
        if (f->wide) slot[1] = v[1];
    }
}
static void rf_prim(JVM *vm, int *a) { JClass *c = prim_class(vm, a[0]); a[0] = c ? vm_class_mirror(vm, c) : 0; }
static void rf_fordesc(JVM *vm, int *a)
{
    char *d = jstr(vm, a[0]);
    JClass *c = class_for_desc(vm, d);
    free(d);
    if (!c) { if (!vm->exc) vm_throw(vm, "java/lang/NoClassDefFoundError", 0); return; }
    a[0] = vm_class_mirror(vm, c);
}
static void rf_modifiers(JVM *vm, int *a) { JClass *c = mirror_class(vm, a[0]); a[0] = c->flags & 0xFFFF & ~0x20; }
static void rf_interfaces(JVM *vm, int *a)
{
    JClass *c = mirror_class(vm, a[0]);
    int arr = vm_new_array(vm, vm_array_class(vm, "[Ljava/lang/Class;"), c->niface), i;
    if (!arr) return;
    vm_pin(vm, arr);
    for (i = 0; i < c->niface; i++) { int m = vm_class_mirror(vm, c->ifaces[i]); OBJ(arr)->d[i] = m; }
    vm_unpin(vm, 1);
    a[0] = arr;
}
static void rf_component(JVM *vm, int *a)
{
    JClass *c = mirror_class(vm, a[0]);
    if (c->name[0] != '[') { a[0] = 0; return; }
    if (c->name[1] == 'L' || c->name[1] == '[') { a[0] = c->elem ? vm_class_mirror(vm, c->elem) : 0; return; }
    { JClass *p = prim_class(vm, c->name[1]); a[0] = p ? vm_class_mirror(vm, p) : 0; }
}
static void rf_assignable(JVM *vm, int *a)
{
    JClass *to = mirror_class(vm, a[0]), *from = mirror_class(vm, a[1]);
    if (!from) { vm_throw(vm, "java/lang/NullPointerException", 0); return; }
    if (is_prim_class(to) || is_prim_class(from)) a[0] = to == from;
    else a[0] = vm_is_subclass(from, to);
}
static void rf_isprim(JVM *vm, int *a) { a[0] = is_prim_class(mirror_class(vm, a[0])); }
static void rf_newarray(JVM *vm, int *a)
{
    JClass *e = mirror_class(vm, a[0]), *ac;
    char n[300];
    if (is_prim_class(e)) {
        if (e->etype == 'V') { iae(vm, "void"); return; }
        n[0] = '['; n[1] = (char)e->etype; n[2] = 0;
    } else if (e->name[0] == '[') sprintf(n, "[%s", e->name);
    else sprintf(n, "[L%s;", e->name);
    ac = vm_array_class(vm, n);
    if (!ac) return;
    a[0] = vm_new_array(vm, ac, a[1]);
}
static void rf_arraylen(JVM *vm, int *a)
{
    Obj *o = OBJ(a[0]);
    if (!o) { vm_throw(vm, "java/lang/NullPointerException", 0); return; }
    if (o->len < 0) { iae(vm, "Argument is not an array"); return; }
    a[0] = o->len;
}
static void rf_arrayget(JVM *vm, int *a)
{
    Obj *o = OBJ(a[0]);
    int i = a[1], et, v[2];
    if (!o) { vm_throw(vm, "java/lang/NullPointerException", 0); return; }
    if (o->len < 0) { iae(vm, "Argument is not an array"); return; }
    if (i < 0 || i >= o->len) { vm_throw(vm, "java/lang/ArrayIndexOutOfBoundsException", 0); return; }
    et = o->cls->etype;
    v[0] = v[1] = 0;
    switch (et) {
    case 'L': case '[': a[0] = o->d[i]; return;
    case 'B': v[0] = ((signed char *)o->d)[i]; break;
    case 'Z': v[0] = ((unsigned char *)o->d)[i]; break;
    case 'C': v[0] = ((unsigned short *)o->d)[i]; break;
    case 'S': v[0] = ((short *)o->d)[i]; break;
    case 'J': case 'D': v[0] = o->d[i * 2]; v[1] = o->d[i * 2 + 1]; break;
    default: v[0] = o->d[i];
    }
    a[0] = box_value(vm, et, v);
}
static void rf_arrayset(JVM *vm, int *a)
{
    Obj *o = OBJ(a[0]);
    int i = a[1], et, v[2];
    if (!o) { vm_throw(vm, "java/lang/NullPointerException", 0); return; }
    if (o->len < 0) { iae(vm, "Argument is not an array"); return; }
    if (i < 0 || i >= o->len) { vm_throw(vm, "java/lang/ArrayIndexOutOfBoundsException", 0); return; }
    et = o->cls->etype;
    if (et == 'L' || et == '[') {
        Obj *x = OBJ(a[2]);
        if (x && o->cls->elem && !vm_is_subclass(x->cls, o->cls->elem)) { iae(vm, "array element type mismatch"); return; }
        o->d[i] = a[2];
        return;
    }
    if (!unbox(vm, et, a[2], v)) { iae(vm, "argument type mismatch"); return; }
    switch (et) {
    case 'B': case 'Z': ((signed char *)o->d)[i] = (signed char)v[0]; break;
    case 'C': case 'S': ((short *)o->d)[i] = (short)v[0]; break;
    case 'J': case 'D': o->d[i * 2] = v[0]; o->d[i * 2 + 1] = v[1]; break;
    default: o->d[i] = v[0];
    }
}

/* Class methods, implemented in Java (java.lang.reflect.Ref) */
static void cls_via_ref(JVM *vm, int *a, const char *name, const char *desc, int nargs, int *args)
{
    if (call_static(vm, "java/lang/reflect/Ref", name, desc, args, nargs)) a[0] = args[0];
}
static void n_cls_declfields(JVM *vm, int *a) { int g[2]; g[0] = a[0]; g[1] = 1; cls_via_ref(vm, a, "fields", "(Ljava/lang/Class;Z)[Ljava/lang/reflect/Field;", 2, g); }
static void n_cls_fields(JVM *vm, int *a) { int g[2]; g[0] = a[0]; g[1] = 0; cls_via_ref(vm, a, "fields", "(Ljava/lang/Class;Z)[Ljava/lang/reflect/Field;", 2, g); }
static void n_cls_declmethods(JVM *vm, int *a) { int g[2]; g[0] = a[0]; g[1] = 1; cls_via_ref(vm, a, "methods", "(Ljava/lang/Class;Z)[Ljava/lang/reflect/Method;", 2, g); }
static void n_cls_methods(JVM *vm, int *a) { int g[2]; g[0] = a[0]; g[1] = 0; cls_via_ref(vm, a, "methods", "(Ljava/lang/Class;Z)[Ljava/lang/reflect/Method;", 2, g); }
static void n_cls_declctors(JVM *vm, int *a) { int g[2]; g[0] = a[0]; g[1] = 1; cls_via_ref(vm, a, "constructors", "(Ljava/lang/Class;Z)[Ljava/lang/reflect/Constructor;", 2, g); }
static void n_cls_ctors(JVM *vm, int *a) { int g[2]; g[0] = a[0]; g[1] = 0; cls_via_ref(vm, a, "constructors", "(Ljava/lang/Class;Z)[Ljava/lang/reflect/Constructor;", 2, g); }
static void n_cls_declfield(JVM *vm, int *a) { int g[3]; g[0] = a[0]; g[1] = a[1]; g[2] = 1; cls_via_ref(vm, a, "field", "(Ljava/lang/Class;Ljava/lang/String;Z)Ljava/lang/reflect/Field;", 3, g); }
static void n_cls_field(JVM *vm, int *a) { int g[3]; g[0] = a[0]; g[1] = a[1]; g[2] = 0; cls_via_ref(vm, a, "field", "(Ljava/lang/Class;Ljava/lang/String;Z)Ljava/lang/reflect/Field;", 3, g); }
static void n_cls_declmethod(JVM *vm, int *a) { int g[4]; g[0] = a[0]; g[1] = a[1]; g[2] = a[2]; g[3] = 1; cls_via_ref(vm, a, "method", "(Ljava/lang/Class;Ljava/lang/String;[Ljava/lang/Class;Z)Ljava/lang/reflect/Method;", 4, g); }
static void n_cls_method(JVM *vm, int *a) { int g[4]; g[0] = a[0]; g[1] = a[1]; g[2] = a[2]; g[3] = 0; cls_via_ref(vm, a, "method", "(Ljava/lang/Class;Ljava/lang/String;[Ljava/lang/Class;Z)Ljava/lang/reflect/Method;", 4, g); }
static void n_cls_declctor(JVM *vm, int *a) { int g[3]; g[0] = a[0]; g[1] = a[1]; g[2] = 1; cls_via_ref(vm, a, "constructor", "(Ljava/lang/Class;[Ljava/lang/Class;Z)Ljava/lang/reflect/Constructor;", 3, g); }
static void n_cls_ctor(JVM *vm, int *a) { int g[3]; g[0] = a[0]; g[1] = a[1]; g[2] = 0; cls_via_ref(vm, a, "constructor", "(Ljava/lang/Class;[Ljava/lang/Class;Z)Ljava/lang/reflect/Constructor;", 3, g); }
static void n_cls_modifiers(JVM *vm, int *a) { rf_modifiers(vm, a); }
static void n_cls_interfaces(JVM *vm, int *a) { rf_interfaces(vm, a); }
static void n_cls_isprim(JVM *vm, int *a) { rf_isprim(vm, a); }
static void n_cls_component(JVM *vm, int *a) { rf_component(vm, a); }
static void n_cls_assignable(JVM *vm, int *a) { rf_assignable(vm, a); }
static void n_cls_isenum(JVM *vm, int *a) { JClass *c = mirror_class(vm, a[0]); a[0] = (c->flags & 0x4000) != 0; }
static void n_cls_cast(JVM *vm, int *a)
{
    JClass *c = mirror_class(vm, a[0]);
    Obj *o = OBJ(a[1]);
    if (o && !vm_is_subclass(o->cls, c)) { char b[300], n1[150], n2[150]; class_name_dots(o->cls, n1); class_name_dots(c, n2); sprintf(b, "Cannot cast %s to %s", n1, n2); vm_throw(vm, "java/lang/ClassCastException", b); return; }
    a[0] = a[1];
}
static void n_cls_gettypename(JVM *vm, int *a) { n_cls_getname(vm, a); }
static void n_cls_hashcode(JVM *vm, int *a) { a[0] = (int)((unsigned)a[0] * 0x9E3779B1u >> 1); }

typedef struct { const char *n; NativeFn f; } RefEnt;
static NativeFn lookup_ref(const char *name)
{
    static const RefEnt t[] = {
        { "count", rf_count }, { "name", rf_name }, { "desc", rf_desc }, { "flags", rf_flags }, { "invoke", rf_invoke },
        { "construct", rf_construct }, { "get", rf_get }, { "set", rf_set }, { "prim", rf_prim }, { "forDesc", rf_fordesc },
        { "modifiers", rf_modifiers }, { "interfaces", rf_interfaces }, { "component", rf_component }, { "assignable", rf_assignable },
        { "newArray", rf_newarray }, { "arrayLength", rf_arraylen }, { "arrayGet", rf_arrayget }, { "arraySet", rf_arrayset },
        { "isPrim", rf_isprim }, { 0, 0 } };
    int i;
    for (i = 0; t[i].n; i++) if (!strcmp(t[i].n, name)) return t[i].f;
    return 0;
}

/* ---------------------------------------------------------------- processes (java.lang.Jvm: spawn, pollExit, kill, release) */
#define J_MAXPROC 16
typedef struct { int used, h, code, done; } JProc;
static JProc jprocs[J_MAXPROC];
#ifdef J_POSIX
#include <stdlib.h>
#else
extern int sys_spawn_h(const char *path, const char *line);
extern int sys_proc_exit(int h, int wait);
extern void sys_proc_kill(int h);
extern void sys_proc_close(int h);
#endif
static void n_jvm_spawn(JVM *vm, int *a)          /* (String[] argv, String outFile) -> handle or -1 */
{
    Obj *av = OBJ(a[0]);
    char line[400], path[200], *tmp;
    int i, slot = -1, n = 0;
    if (!av || av->len < 1) { vm_throw(vm, "java/lang/IndexOutOfBoundsException", 0); return; }
    for (i = 0; i < J_MAXPROC; i++) if (!jprocs[i].used) { slot = i; break; }
    if (slot < 0) { vm_throw(vm, "java/io/IOException", "too many child processes"); return; }
    line[0] = 0;
    for (i = 0; i < av->len; i++) {
        char *t = jstr(vm, OBJ(a[0])->d[i]);
        int space = strchr(t, ' ') != 0 && t[0] != '"';
        if (i == 0) { strncpy(path, t, sizeof path - 1); path[sizeof path - 1] = 0; }
        if (n + (int)strlen(t) + 4 >= (int)sizeof line) { free(t); vm_throw(vm, "java/io/IOException", "command line too long"); return; }
        if (i) line[n++] = ' ';
        if (space) line[n++] = '"';
        strcpy(line + n, t); n += (int)strlen(t);
        if (space) { line[n++] = '"'; line[n] = 0; }
        free(t);
    }
    if (OBJ(a[1])) {
        tmp = jstr(vm, a[1]);
        if (n + (int)strlen(tmp) + 4 >= (int)sizeof line) { free(tmp); vm_throw(vm, "java/io/IOException", "command line too long"); return; }
        strcat(line, " > "); strcat(line, tmp);
        free(tmp);
    }
    memset(&jprocs[slot], 0, sizeof jprocs[slot]);
#ifdef J_POSIX
    {
        int r;
        vm_flush(vm);
        r = system(line);                     /* the PC test build runs the child to completion */
        jprocs[slot].used = 1; jprocs[slot].done = 1;
        jprocs[slot].code = (r == -1) ? -1 : (r >> 8) & 255;
        if (r != 0 && jprocs[slot].code == 127) { jprocs[slot].used = 0; a[0] = -1; return; }
    }
#else
    {
        int h;
        char *rest = strchr(line, ' ');
        (void)rest;
        h = sys_spawn_h(path, line);
        if (h < 0 && !strchr(path, '\\') && !strchr(path, ':') && strlen(path) < 100) {
            /* a bare program name: the tools directory, then the system directory (there is no search path) */
            static const char *dirs[2] = { "\\TC\\BIN\\", "\\Windows\\System32\\" };
            int d;
            for (d = 0; d < 2 && h < 0; d++) {
                char full[160];
                strcpy(full, dirs[d]); strcat(full, path);
                if (!strchr(path, '.')) strcat(full, ".EXE");
                h = sys_spawn_h(full, line);
            }
        }
        if (h < 0) { a[0] = -1; return; }
        jprocs[slot].used = 1; jprocs[slot].h = h;
    }
#endif
    a[0] = slot;
}
static void n_jvm_pollexit(JVM *vm, int *a)       /* (int h, boolean wait) -> exit code, or -2000000 while it runs */
{
    int h = a[0];
    if (h < 0 || h >= J_MAXPROC || !jprocs[h].used) { a[0] = -1; return; }
    if (!jprocs[h].done) {
#ifndef J_POSIX
        int r = sys_proc_exit(jprocs[h].h, a[1]);
        if (r == -2000000) { a[0] = r; return; }
        jprocs[h].code = r; jprocs[h].done = 1;
#endif
    }
    a[0] = jprocs[h].code;
}
static void n_jvm_kill(JVM *vm, int *a)
{
    int h = a[0];
    if (h < 0 || h >= J_MAXPROC || !jprocs[h].used || jprocs[h].done) return;
#ifndef J_POSIX
    sys_proc_kill(jprocs[h].h);
#endif
}
static void n_jvm_release(JVM *vm, int *a)
{
    int h = a[0];
    if (h < 0 || h >= J_MAXPROC || !jprocs[h].used) return;
#ifndef J_POSIX
    sys_proc_close(jprocs[h].h);
#endif
    jprocs[h].used = 0;
}
static void n_rt_exec_s(JVM *vm, int *a)          /* Runtime.exec(String) */
{
    int args[1];
    args[0] = a[1];
    if (call_static(vm, "java/lang/ProcessBuilder", "execLine", "(Ljava/lang/String;)Ljava/lang/Process;", args, 1)) a[0] = args[0];
}
static void n_rt_exec_a(JVM *vm, int *a)          /* Runtime.exec(String[]) */
{
    int args[1];
    args[0] = a[1];
    if (call_static(vm, "java/lang/ProcessBuilder", "execArray", "([Ljava/lang/String;)Ljava/lang/Process;", args, 1)) a[0] = args[0];
}

/* ---------------------------------------------------------------- charsets (the codecs are java.nio.charset.Charset) */
static void n_str_getbytes_name(JVM *vm, int *a)     /* getBytes(String charsetName) */
{
    int g[2];
    if (!OBJ(a[1])) { vm_throw(vm, "java/lang/NullPointerException", 0); return; }
    g[0] = a[0]; g[1] = a[1];
    if (call_static(vm, "java/nio/charset/Charset", "encodeName", "(Ljava/lang/String;Ljava/lang/String;)[B", g, 2)) a[0] = g[0];
}
static void n_str_getbytes_cs(JVM *vm, int *a)       /* getBytes(Charset) */
{
    int g[2];
    if (!OBJ(a[1])) { vm_throw(vm, "java/lang/NullPointerException", 0); return; }
    g[0] = a[0]; g[1] = a[1];
    if (call_static(vm, "java/nio/charset/Charset", "encodeCs", "(Ljava/lang/String;Ljava/nio/charset/Charset;)[B", g, 2)) a[0] = g[0];
}
static void init_decoded(JVM *vm, int self, int *g, const char *fn, const char *desc)
{
    if (call_static(vm, "java/nio/charset/Charset", fn, desc, g, 4)) copy_into(vm, self, SCH(g[0]), SLEN(g[0]));
}
static void n_str_init_b_name(JVM *vm, int *a)       /* String(byte[], String) */
{
    int g[4];
    Obj *b = OBJ(a[1]);
    if (!b || !OBJ(a[2])) { vm_throw(vm, "java/lang/NullPointerException", 0); return; }
    g[0] = a[1]; g[1] = 0; g[2] = b->len; g[3] = a[2];
    init_decoded(vm, a[0], g, "decodeName", "([BIILjava/lang/String;)Ljava/lang/String;");
}
static void n_str_init_b_cs(JVM *vm, int *a)         /* String(byte[], Charset) */
{
    int g[4];
    Obj *b = OBJ(a[1]);
    if (!b || !OBJ(a[2])) { vm_throw(vm, "java/lang/NullPointerException", 0); return; }
    g[0] = a[1]; g[1] = 0; g[2] = b->len; g[3] = a[2];
    init_decoded(vm, a[0], g, "decodeCs", "([BIILjava/nio/charset/Charset;)Ljava/lang/String;");
}
static void n_str_init_b3_name(JVM *vm, int *a)      /* String(byte[], int, int, String) */
{
    int g[4];
    Obj *b = OBJ(a[1]);
    if (!b || !OBJ(a[4])) { vm_throw(vm, "java/lang/NullPointerException", 0); return; }
    if (a[2] < 0 || a[3] < 0 || a[2] + a[3] > b->len) { vm_throw(vm, "java/lang/StringIndexOutOfBoundsException", "offset/length out of range"); return; }
    g[0] = a[1]; g[1] = a[2]; g[2] = a[3]; g[3] = a[4];
    init_decoded(vm, a[0], g, "decodeName", "([BIILjava/lang/String;)Ljava/lang/String;");
}
static void n_str_init_b3_cs(JVM *vm, int *a)        /* String(byte[], int, int, Charset) */
{
    int g[4];
    Obj *b = OBJ(a[1]);
    if (!b || !OBJ(a[4])) { vm_throw(vm, "java/lang/NullPointerException", 0); return; }
    if (a[2] < 0 || a[3] < 0 || a[2] + a[3] > b->len) { vm_throw(vm, "java/lang/StringIndexOutOfBoundsException", "offset/length out of range"); return; }
    g[0] = a[1]; g[1] = a[2]; g[2] = a[3]; g[3] = a[4];
    init_decoded(vm, a[0], g, "decodeCs", "([BIILjava/nio/charset/Charset;)Ljava/lang/String;");
}
static void n_short_compare(JVM *vm, int *a) { a[0] = a[0] - a[1]; }

#include "jnet.c"
static NativeFn lookup4(const char *cls, const char *name, const char *desc)
{
    (void)desc;
    if (!strcmp(cls, "java/net/Net")) return lookup_net(name);
    if (!strcmp(cls, "java/lang/reflect/Ref")) return lookup_ref(name);
    if (!strcmp(cls, "java/lang/Jvm")) {
        if (!strcmp(name, "spawn")) return n_jvm_spawn;
        if (!strcmp(name, "pollExit")) return n_jvm_pollexit;
        if (!strcmp(name, "kill")) return n_jvm_kill;
        if (!strcmp(name, "release")) return n_jvm_release;
    }
    return 0;
}
