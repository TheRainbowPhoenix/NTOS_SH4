package java.lang.reflect;
public final class Field extends AccessibleObject implements Member {
    private final Class decl; private final int idx;
    Field(Class c, int i) { decl = c; idx = i; }
    public Class<?> getDeclaringClass() { return decl; }
    public String getName() { return Ref.name(decl, 0, idx); }
    public int getModifiers() { return Ref.flags(decl, 0, idx) & 0xdf; }
    public Class<?> getType() { return Ref.forDesc(Ref.desc(decl, 0, idx)); }
    public Object get(Object o) throws IllegalAccessException { return Ref.get(decl, idx, o); }
    public void set(Object o, Object v) throws IllegalAccessException { Ref.set(decl, idx, o, v); }
    public int getInt(Object o) throws IllegalAccessException { return ((Number) Ref.get(decl, idx, o)).intValue(); }
    public long getLong(Object o) throws IllegalAccessException { return ((Number) Ref.get(decl, idx, o)).longValue(); }
    public double getDouble(Object o) throws IllegalAccessException { return ((Number) Ref.get(decl, idx, o)).doubleValue(); }
    public float getFloat(Object o) throws IllegalAccessException { return ((Number) Ref.get(decl, idx, o)).floatValue(); }
    public short getShort(Object o) throws IllegalAccessException { return ((Number) Ref.get(decl, idx, o)).shortValue(); }
    public byte getByte(Object o) throws IllegalAccessException { return ((Number) Ref.get(decl, idx, o)).byteValue(); }
    public char getChar(Object o) throws IllegalAccessException { return ((Character) Ref.get(decl, idx, o)).charValue(); }
    public boolean getBoolean(Object o) throws IllegalAccessException { return ((Boolean) Ref.get(decl, idx, o)).booleanValue(); }
    public void setInt(Object o, int v) throws IllegalAccessException { Ref.set(decl, idx, o, new Integer(v)); }
    public void setLong(Object o, long v) throws IllegalAccessException { Ref.set(decl, idx, o, new Long(v)); }
    public void setDouble(Object o, double v) throws IllegalAccessException { Ref.set(decl, idx, o, new Double(v)); }
    public void setBoolean(Object o, boolean v) throws IllegalAccessException { Ref.set(decl, idx, o, v ? Boolean.TRUE : Boolean.FALSE); }
    public boolean equals(Object o) { return o instanceof Field && ((Field) o).decl == decl && ((Field) o).idx == idx; }
    public int hashCode() { return decl.getName().hashCode() ^ getName().hashCode(); }
    public String toString() {
        String m = Modifier.toString(getModifiers());
        return (m.length() > 0 ? m + " " : "") + Ref.typeName(getType()) + " " + decl.getName() + "." + getName();
    }
}
