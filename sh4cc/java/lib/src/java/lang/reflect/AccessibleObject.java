package java.lang.reflect;
public class AccessibleObject {
    boolean accessible;
    protected AccessibleObject() { }
    public void setAccessible(boolean b) { accessible = b; }
    public boolean isAccessible() { return accessible; }
    public static void setAccessible(AccessibleObject[] a, boolean b) { for (int i = 0; i < a.length; i++) a[i].accessible = b; }
}
