package java.util;
public class TreeSet<E> extends AbstractSet<E> implements SortedSet<E>, Cloneable, java.io.Serializable {
    TreeMap<E, Object> m;
    public TreeSet() { m = new TreeMap<E, Object>(); }
    public TreeSet(Comparator<? super E> c) { m = new TreeMap<E, Object>(c); }
    public TreeSet(Collection<? extends E> c) { m = new TreeMap<E, Object>(); addAll(c); }
    public int size() { return m.size(); }
    public boolean contains(Object o) { return m.containsKey(o); }
    public boolean add(E e) { if (m.containsKey(e)) return false; m.put(e, Boolean.TRUE); return true; }
    public boolean remove(Object o) { if (!m.containsKey(o)) return false; m.remove(o); return true; }
    public void clear() { m.clear(); }
    public Iterator<E> iterator() { return m.keySet().iterator(); }
    public Iterator<E> descendingIterator() { return m.descendingKeySet().iterator(); }
    public Comparator<? super E> comparator() { return m.comparator(); }
    public E first() { return m.firstKey(); }
    public E last() { return m.lastKey(); }
    public E floor(E e) { return m.floorKey(e); }
    public E lower(E e) { return m.lowerKey(e); }
    public E ceiling(E e) { return m.ceilingKey(e); }
    public E higher(E e) { return m.higherKey(e); }
    public E pollFirst() { Map.Entry<E, Object> x = m.pollFirstEntry(); return x == null ? null : x.getKey(); }
    public E pollLast() { Map.Entry<E, Object> x = m.pollLastEntry(); return x == null ? null : x.getKey(); }
    public SortedSet<E> headSet(E to) { TreeSet<E> s = new TreeSet<E>(m.cmp); s.m = (TreeMap<E, Object>) m.headMap(to); return s; }
    public SortedSet<E> tailSet(E from) { TreeSet<E> s = new TreeSet<E>(m.cmp); s.m = (TreeMap<E, Object>) m.tailMap(from); return s; }
    public SortedSet<E> subSet(E from, E to) { TreeSet<E> s = new TreeSet<E>(m.cmp); s.m = (TreeMap<E, Object>) m.subMap(from, to); return s; }
    public Object clone() { return new TreeSet<E>(this); }
}
