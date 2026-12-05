package java.util;
public class LinkedHashSet<E> extends HashSet<E> {
    public LinkedHashSet() { super(true); }
    public LinkedHashSet(int cap) { super(true); }
    public LinkedHashSet(Collection<? extends E> c) { super(true); addAll(c); }
}
