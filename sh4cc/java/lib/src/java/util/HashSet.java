package java.util;
public class HashSet<E> extends AbstractSet<E> implements Set<E>, Cloneable, java.io.Serializable {
    HashMap<E, Object> m;
    public HashSet() { m = new HashMap<E, Object>(); }
    public HashSet(int cap) { m = new HashMap<E, Object>(cap); }
    public HashSet(int cap, float lf) { m = new HashMap<E, Object>(cap); }
    public HashSet(Collection<? extends E> c) { m = new HashMap<E, Object>(Math.max((int) (c.size() / .75f) + 1, 16)); addAll(c); }
    HashSet(boolean linked) { m = new LinkedHashMap<E, Object>(); }
    public int size() { return m.size(); }
    public boolean isEmpty() { return m.size() == 0; }
    public boolean contains(Object o) { return m.containsKey(o); }
    public boolean add(E e) { if (m.containsKey(e)) return false; m.put(e, Boolean.TRUE); return true; }
    public boolean remove(Object o) { if (!m.containsKey(o)) return false; m.remove(o); return true; }
    public void clear() { m.clear(); }
    public Iterator<E> iterator() { return m.keySet().iterator(); }
    public Object clone() { HashSet<E> s = new HashSet<E>(); s.addAll(this); return s; }
}
