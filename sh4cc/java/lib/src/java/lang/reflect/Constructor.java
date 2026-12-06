package java.lang.reflect;
public final class Constructor<T> extends AccessibleObject implements Member {
    private final Class decl; private final int idx;
    Constructor(Class c, int i) { decl = c; idx = i; }
    public Class<T> getDeclaringClass() { return decl; }
    public String getName() { return decl.getName(); }
    public int getModifiers() { return Ref.flags(decl, 2, idx) & 7; }
    public Class<?>[] getParameterTypes() { return Ref.params(Ref.desc(decl, 2, idx)); }
    public int getParameterCount() { return getParameterTypes().length; }
    public boolean isVarArgs() { return (Ref.flags(decl, 2, idx) & 0x80) != 0; }
    public T newInstance(Object... args) throws InstantiationException, IllegalAccessException, IllegalArgumentException, InvocationTargetException {
        if (Modifier.isAbstract(Ref.modifiers(decl))) throw new InstantiationException(decl.getName());
        return (T) Ref.construct(decl, idx, args == null ? new Object[0] : args);
    }
    public boolean equals(Object o) { return o instanceof Constructor && ((Constructor) o).decl == decl && ((Constructor) o).idx == idx; }
    public int hashCode() { return decl.getName().hashCode(); }
    public String toString() {
        String m = Modifier.toString(getModifiers());
        StringBuffer sb = new StringBuffer();
        if (m.length() > 0) sb.append(m).append(' ');
        sb.append(decl.getName()).append('(');
        Class[] p = getParameterTypes();
        for (int i = 0; i < p.length; i++) { if (i > 0) sb.append(','); sb.append(Ref.typeName(p[i])); }
        return sb.append(')').toString();
    }
}
