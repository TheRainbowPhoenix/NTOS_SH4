package java.lang.reflect;
public final class Array {
    private Array() { }
    public static Object newInstance(Class<?> elem, int n) throws NegativeArraySizeException {
        if (n < 0) throw new NegativeArraySizeException(String.valueOf(n));
        return Ref.newArray(elem, n);
    }
    public static int getLength(Object a) { return Ref.arrayLength(a); }
    public static Object get(Object a, int i) { return Ref.arrayGet(a, i); }
    public static void set(Object a, int i, Object v) { Ref.arraySet(a, i, v); }
    public static int getInt(Object a, int i) { return ((Number) Ref.arrayGet(a, i)).intValue(); }
    public static long getLong(Object a, int i) { return ((Number) Ref.arrayGet(a, i)).longValue(); }
    public static double getDouble(Object a, int i) { return ((Number) Ref.arrayGet(a, i)).doubleValue(); }
    public static void setInt(Object a, int i, int v) { Ref.arraySet(a, i, new Integer(v)); }
}
