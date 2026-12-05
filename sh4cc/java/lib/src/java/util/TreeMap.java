package java.util;
/* an AVL tree; the iterators walk a snapshot of the entries in key order */
public class TreeMap<K, V> extends AbstractMap<K, V> implements SortedMap<K, V>, Cloneable, java.io.Serializable {
    static class Node implements Map.Entry {
        Object k, v; Node l, r; int ht = 1;
        Node(Object k, Object v) { this.k = k; this.v = v; }
        public Object getKey() { return k; } public Object getValue() { return v; } public Object setValue(Object nv) { Object o = v; v = nv; return o; }
        public boolean equals(Object o) { if (!(o instanceof Map.Entry)) return false; Map.Entry x = (Map.Entry) o; return (k == null ? x.getKey() == null : k.equals(x.getKey())) && (v == null ? x.getValue() == null : v.equals(x.getValue())); }
        public int hashCode() { return (k == null ? 0 : k.hashCode()) ^ (v == null ? 0 : v.hashCode()); }
        public String toString() { return String.valueOf(k) + "=" + String.valueOf(v); }
    }
    Node root; int n, mod; Comparator<? super K> cmp;
    public TreeMap() { }
    public TreeMap(Comparator<? super K> c) { cmp = c; }
    public TreeMap(Map<? extends K, ? extends V> m) { putAll(m); }
    int compare(Object a, Object b) { return cmp != null ? cmp.compare((K) a, (K) b) : ((Comparable) a).compareTo(b); }
    public Comparator<? super K> comparator() { return cmp; }
    static int ht(Node x) { return x == null ? 0 : x.ht; }
    static void fix(Node x) { int a = ht(x.l), b = ht(x.r); x.ht = (a > b ? a : b) + 1; }
    static Node rotR(Node x) { Node y = x.l; x.l = y.r; y.r = x; fix(x); fix(y); return y; }
    static Node rotL(Node x) { Node y = x.r; x.r = y.l; y.l = x; fix(x); fix(y); return y; }
    static Node bal(Node x) {
        fix(x); int b = ht(x.l) - ht(x.r);
        if (b > 1) { if (ht(x.l.l) < ht(x.l.r)) x.l = rotL(x.l); return rotR(x); }
        if (b < -1) { if (ht(x.r.r) < ht(x.r.l)) x.r = rotR(x.r); return rotL(x); }
        return x;
    }
    Object old; boolean found;
    Node ins(Node x, Object k, Object v) {
        if (x == null) { n++; mod++; return new Node(k, v); }
        int c = compare(k, x.k);
        if (c < 0) x.l = ins(x.l, k, v); else if (c > 0) x.r = ins(x.r, k, v); else { old = x.v; found = true; x.v = v; return x; }
        return bal(x);
    }
    public V put(K k, V v) {
        if (k == null && cmp == null) throw new NullPointerException();
        if (root == null) compare(k, k);
        old = null; found = false; root = ins(root, k, v); return found ? (V) old : null;
    }
    Node find(Object k) {
        if (k == null && cmp == null) throw new NullPointerException();
        Node x = root; while (x != null) { int c = compare(k, x.k); if (c == 0) return x; x = c < 0 ? x.l : x.r; } return null;
    }
    public V get(Object k) { Node x = find(k); return x == null ? null : (V) x.v; }
    public boolean containsKey(Object k) { return find(k) != null; }
    public int size() { return n; }
    static Node minNode(Node x) { while (x.l != null) x = x.l; return x; }
    Node delMin(Node x) { if (x.l == null) return x.r; x.l = delMin(x.l); return bal(x); }
    Node del(Node x, Object k) {
        if (x == null) return null;
        int c = compare(k, x.k);
        if (c < 0) x.l = del(x.l, k); else if (c > 0) x.r = del(x.r, k);
        else {
            found = true; old = x.v; n--; mod++;
            if (x.l == null) return x.r; if (x.r == null) return x.l;
            Node m = minNode(x.r); m.r = delMin(x.r); m.l = x.l; x = m;
        }
        return bal(x);
    }
    public V remove(Object k) { if (k == null && cmp == null) throw new NullPointerException(); found = false; old = null; root = del(root, k); return found ? (V) old : null; }
    public void clear() { root = null; n = 0; mod++; }
    Node[] nodes() { Node[] r = new Node[n]; fill(root, r, new int[1]); return r; }
    static void fill(Node x, Node[] r, int[] i) { if (x == null) return; fill(x.l, r, i); r[i[0]++] = x; fill(x.r, r, i); }
    public K firstKey() { if (root == null) throw new NoSuchElementException(); return (K) minNode(root).k; }
    public K lastKey() { if (root == null) throw new NoSuchElementException(); Node x = root; while (x.r != null) x = x.r; return (K) x.k; }
    public Map.Entry<K, V> firstEntry() { return root == null ? null : (Map.Entry<K, V>) minNode(root); }
    public Map.Entry<K, V> lastEntry() { if (root == null) return null; Node x = root; while (x.r != null) x = x.r; return (Map.Entry<K, V>) x; }
    public Map.Entry<K, V> pollFirstEntry() { Map.Entry<K, V> e = firstEntry(); if (e != null) remove(e.getKey()); return e; }
    public Map.Entry<K, V> pollLastEntry() { Map.Entry<K, V> e = lastEntry(); if (e != null) remove(e.getKey()); return e; }
    /* greatest key <= k (floor), < k (lower), least key >= k (ceiling), > k (higher) */
    Node nav(Object k, boolean below, boolean incl) {
        Node x = root, best = null;
        while (x != null) {
            int c = compare(k, x.k);
            if (c == 0 && incl) return x;
            if (below) { if (c > 0) { best = x; x = x.r; } else x = x.l; }
            else { if (c < 0) { best = x; x = x.l; } else x = x.r; }
        }
        return best;
    }
    public K floorKey(K k) { Node x = nav(k, true, true); return x == null ? null : (K) x.k; }
    public K lowerKey(K k) { Node x = nav(k, true, false); return x == null ? null : (K) x.k; }
    public K ceilingKey(K k) { Node x = nav(k, false, true); return x == null ? null : (K) x.k; }
    public K higherKey(K k) { Node x = nav(k, false, false); return x == null ? null : (K) x.k; }
    public Map.Entry<K, V> floorEntry(K k) { return (Map.Entry<K, V>) nav(k, true, true); }
    public Map.Entry<K, V> lowerEntry(K k) { return (Map.Entry<K, V>) nav(k, true, false); }
    public Map.Entry<K, V> ceilingEntry(K k) { return (Map.Entry<K, V>) nav(k, false, true); }
    public Map.Entry<K, V> higherEntry(K k) { return (Map.Entry<K, V>) nav(k, false, false); }
    public SortedMap<K, V> headMap(K to) { TreeMap<K, V> m = new TreeMap<K, V>(cmp); Node[] ns = nodes(); for (int i = 0; i < ns.length; i++) if (compare(ns[i].k, to) < 0) m.put((K) ns[i].k, (V) ns[i].v); return m; }
    public SortedMap<K, V> tailMap(K from) { TreeMap<K, V> m = new TreeMap<K, V>(cmp); Node[] ns = nodes(); for (int i = 0; i < ns.length; i++) if (compare(ns[i].k, from) >= 0) m.put((K) ns[i].k, (V) ns[i].v); return m; }
    public SortedMap<K, V> subMap(K from, K to) { TreeMap<K, V> m = new TreeMap<K, V>(cmp); Node[] ns = nodes(); for (int i = 0; i < ns.length; i++) if (compare(ns[i].k, from) >= 0 && compare(ns[i].k, to) < 0) m.put((K) ns[i].k, (V) ns[i].v); return m; }
    class It implements Iterator {
        Node[] ns = nodes(); int i = 0; Node last; int exp = mod; int kind; boolean desc;
        It(int kind, boolean desc) { this.kind = kind; this.desc = desc; if (desc) i = ns.length - 1; }
        public boolean hasNext() { return desc ? i >= 0 : i < ns.length; }
        public Object next() {
            if (exp != mod) throw new ConcurrentModificationException();
            if (!hasNext()) throw new NoSuchElementException();
            last = ns[desc ? i-- : i++]; return kind == 0 ? last.k : (kind == 1 ? last.v : (Object) last);
        }
        public void remove() { if (last == null) throw new IllegalStateException(); TreeMap.this.remove(last.k); last = null; exp = mod; }
    }
    public Set<K> keySet() { return new AbstractSet<K>() { public int size() { return n; } public boolean contains(Object o) { return containsKey(o); } public boolean remove(Object o) { if (!containsKey(o)) return false; TreeMap.this.remove(o); return true; } public void clear() { TreeMap.this.clear(); } public Iterator<K> iterator() { return (Iterator<K>) new It(0, false); } }; }
    public Set<K> descendingKeySet() { return new AbstractSet<K>() { public int size() { return n; } public Iterator<K> iterator() { return (Iterator<K>) new It(0, true); } }; }
    public Collection<V> values() { return new AbstractCollection<V>() { public int size() { return n; } public void clear() { TreeMap.this.clear(); } public Iterator<V> iterator() { return (Iterator<V>) new It(1, false); } }; }
    public Set<Map.Entry<K, V>> entrySet() { return new AbstractSet<Map.Entry<K, V>>() { public int size() { return n; } public void clear() { TreeMap.this.clear(); } public Iterator<Map.Entry<K, V>> iterator() { return (Iterator<Map.Entry<K, V>>) new It(2, false); } }; }
    public Object clone() { return new TreeMap<K, V>(this); }
}
