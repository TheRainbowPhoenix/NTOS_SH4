package java.lang.reflect;

import java.util.ArrayList;

/** natives of the VM behind java.lang.Class and java.lang.reflect (kind: 0 field, 1 method, 2 constructor) */
public final class Ref {
    private Ref() { }
    public static native int count(Class c, int kind);
    public static native String name(Class c, int kind, int idx);
    public static native String desc(Class c, int kind, int idx);
    public static native int flags(Class c, int kind, int idx);
    public static native Object invoke(Class c, int idx, Object target, Object[] args) throws InvocationTargetException;
    public static native Object construct(Class c, int idx, Object[] args) throws InvocationTargetException;
    public static native Object get(Class c, int idx, Object target);
    public static native void set(Class c, int idx, Object target, Object v);
    public static native Class prim(char ch);
    public static native Class forDesc(String desc);
    public static native int modifiers(Class c);
    public static native Class[] interfaces(Class c);
    public static native Class component(Class c);
    public static native boolean assignable(Class to, Class from);
    public static native Object newArray(Class elem, int n);
    public static native int arrayLength(Object a);
    public static native Object arrayGet(Object a, int i);
    public static native void arraySet(Object a, int i, Object v);
    public static native boolean isPrim(Class c);

    /** parameter types of a method descriptor */
    static Class[] params(String d) {
        ArrayList l = new ArrayList();
        int i = 1;
        while (d.charAt(i) != ')') {
            int s = i;
            while (d.charAt(i) == '[') i++;
            if (d.charAt(i) == 'L') i = d.indexOf(';', i);
            i++;
            l.add(forDesc(d.substring(s, i)));
        }
        Class[] r = new Class[l.size()];
        for (int k = 0; k < r.length; k++) r[k] = (Class) l.get(k);
        return r;
    }
    static Class ret(String d) { return d.charAt(d.indexOf(')') + 1) == 'V' ? prim('V') : forDesc(d.substring(d.indexOf(')') + 1)); }

    public static Field[] fields(Class c, boolean declared) {
        ArrayList l = new ArrayList();
        collectFields(c, declared, l);
        Field[] r = new Field[l.size()];
        for (int i = 0; i < r.length; i++) r[i] = (Field) l.get(i);
        return r;
    }
    private static void collectFields(Class c, boolean declared, ArrayList out) {
        int n = count(c, 0);
        for (int i = 0; i < n; i++) {
            int f = flags(c, 0, i);
            if (!declared && (f & Modifier.PUBLIC) == 0) continue;
            out.add(new Field(c, i));
        }
        if (declared) return;
        Class[] in = interfaces(c);
        for (int i = 0; i < in.length; i++) collectFields(in[i], false, out);
        Class s = c.getSuperclass();
        if (s != null) collectFields(s, false, out);
    }
    public static Method[] methods(Class c, boolean declared) {
        ArrayList l = new ArrayList();
        if (declared) {
            int n = count(c, 1);
            for (int i = 0; i < n; i++) l.add(new Method(c, i));
        } else collectMethods(c, l, new ArrayList());
        Method[] r = new Method[l.size()];
        for (int i = 0; i < r.length; i++) r[i] = (Method) l.get(i);
        return r;
    }
    private static void collectMethods(Class c, ArrayList out, ArrayList seen) {
        int n = count(c, 1);
        for (int i = 0; i < n; i++) {
            if ((flags(c, 1, i) & Modifier.PUBLIC) == 0) continue;
            String key = name(c, 1, i) + desc(c, 1, i);
            if (seen.contains(key)) continue;
            seen.add(key);
            out.add(new Method(c, i));
        }
        Class s = c.getSuperclass();
        if (s != null) collectMethods(s, out, seen);
        Class[] in = interfaces(c);
        for (int i = 0; i < in.length; i++) collectMethods(in[i], out, seen);
    }
    public static Constructor[] constructors(Class c, boolean declared) {
        ArrayList l = new ArrayList();
        int n = count(c, 2);
        for (int i = 0; i < n; i++) if (declared || (flags(c, 2, i) & Modifier.PUBLIC) != 0) l.add(new Constructor(c, i));
        Constructor[] r = new Constructor[l.size()];
        for (int i = 0; i < r.length; i++) r[i] = (Constructor) l.get(i);
        return r;
    }
    static boolean same(Class[] a, Class[] b) {
        if (b == null) b = new Class[0];
        if (a.length != b.length) return false;
        for (int i = 0; i < a.length; i++) if (a[i] != b[i]) return false;
        return true;
    }
    public static Field field(Class c, String name, boolean declared) throws NoSuchFieldException {
        Field[] f = fields(c, declared);
        for (int i = 0; i < f.length; i++) if (f[i].getName().equals(name)) return f[i];
        if (declared) {
            int n = count(c, 0);
            throw new NoSuchFieldException(name);
        }
        throw new NoSuchFieldException(name);
    }
    public static Method method(Class c, String name, Class[] types, boolean declared) throws NoSuchMethodException {
        Method[] m = methods(c, declared);
        for (int i = 0; i < m.length; i++) if (m[i].getName().equals(name) && same(m[i].getParameterTypes(), types)) return m[i];
        throw new NoSuchMethodException(c.getName() + "." + name + typesString(types));
    }
    public static Constructor constructor(Class c, Class[] types, boolean declared) throws NoSuchMethodException {
        Constructor[] m = constructors(c, declared);
        for (int i = 0; i < m.length; i++) if (same(m[i].getParameterTypes(), types)) return m[i];
        throw new NoSuchMethodException(c.getName() + ".<init>" + typesString(types));
    }
    static String typesString(Class[] t) {
        StringBuffer sb = new StringBuffer("(");
        if (t != null) for (int i = 0; i < t.length; i++) { if (i > 0) sb.append(','); sb.append(t[i] == null ? "null" : t[i].getName()); }
        return sb.append(')').toString();
    }
    static String typeName(Class c) { return c.isArray() ? typeName(c.getComponentType()) + "[]" : c.getName(); }
}
