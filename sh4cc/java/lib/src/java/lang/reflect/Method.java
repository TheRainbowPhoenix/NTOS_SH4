package java.lang.reflect;
public final class Method extends AccessibleObject implements Member {
    private final Class decl; private final int idx;
    Method(Class c, int i) { decl = c; idx = i; }
    public Class<?> getDeclaringClass() { return decl; }
    public String getName() { return Ref.name(decl, 1, idx); }
    public int getModifiers() { return Ref.flags(decl, 1, idx) & 0xd3f; }
    public Class<?> getReturnType() { return Ref.ret(Ref.desc(decl, 1, idx)); }
    public Class<?>[] getParameterTypes() { return Ref.params(Ref.desc(decl, 1, idx)); }
    public int getParameterCount() { return getParameterTypes().length; }
    public Class<?>[] getExceptionTypes() { return new Class[0]; }
    public boolean isVarArgs() { return (Ref.flags(decl, 1, idx) & 0x80) != 0; }
    public boolean isSynthetic() { return (Ref.flags(decl, 1, idx) & 0x1000) != 0; }
    public Object invoke(Object target, Object... args) throws IllegalAccessException, IllegalArgumentException, InvocationTargetException {
        return Ref.invoke(decl, idx, target, args == null ? new Object[0] : args);
    }
    public boolean equals(Object o) { return o instanceof Method && ((Method) o).decl == decl && ((Method) o).idx == idx; }
    public int hashCode() { return decl.getName().hashCode() ^ getName().hashCode(); }
    public String toString() {
        String m = Modifier.toString(getModifiers());
        StringBuffer sb = new StringBuffer();
        if (m.length() > 0) sb.append(m).append(' ');
        sb.append(Ref.typeName(getReturnType())).append(' ').append(decl.getName()).append('.').append(getName()).append('(');
        Class[] p = getParameterTypes();
        for (int i = 0; i < p.length; i++) { if (i > 0) sb.append(','); sb.append(Ref.typeName(p[i])); }
        return sb.append(')').toString();
    }
}
