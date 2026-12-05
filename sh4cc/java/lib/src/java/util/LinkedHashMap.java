package java.util;
public class LinkedHashMap<K, V> extends HashMap<K, V> {
    public LinkedHashMap() { super(); linked = true; }
    public LinkedHashMap(int cap) { super(cap); linked = true; }
    public LinkedHashMap(int cap, float lf) { super(cap); linked = true; }
    public LinkedHashMap(int cap, float lf, boolean accessOrder) { super(cap); linked = true; access = accessOrder; }
    public LinkedHashMap(Map<? extends K, ? extends V> m) { super(); linked = true; putAll(m); }
}
