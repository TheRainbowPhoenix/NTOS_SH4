package java.util;
/* iteration order follows the JDK: bucket by bucket (table size a power of two, hash spread by h ^ h>>>16, chains in insertion order),
 * or the linked order for LinkedHashMap */
public class HashMap<K, V> extends AbstractMap<K, V> implements Map<K, V>, Cloneable, java.io.Serializable {
    static class Node implements Map.Entry {
        public Object getKey() { return k; } public Object getValue() { return v; } public Object setValue(Object nv) { Object o = v; v = nv; return o; }
        public boolean equals(Object o) { if (!(o instanceof Map.Entry)) return false; Map.Entry x = (Map.Entry) o; return (k == null ? x.getKey() == null : k.equals(x.getKey())) && (v == null ? x.getValue() == null : v.equals(x.getValue())); }
        public int hashCode() { return (k == null ? 0 : k.hashCode()) ^ (v == null ? 0 : v.hashCode()); }
        public String toString() { return String.valueOf(k) + "=" + String.valueOf(v); }
        Object k; Object v; int h; Node next; Node before, after; }
    Node[] tab; int n, thr, mod; Node head, tail; boolean linked, access;
    public HashMap() { }
    public HashMap(int cap) {
        if (cap < 0) throw new IllegalArgumentException("Illegal initial capacity: " + cap);
        int c = 1; while (c < cap) c <<= 1; thr = c;
    }
    public HashMap(int cap, float lf) { this(cap); }
    public HashMap(Map<? extends K, ? extends V> m) { int c = (int) (m.size() / 0.75f + 1.0f); int t = 1; while (t < c) t <<= 1; thr = t < 16 ? (m.size() > 0 ? t : 0) : t; putAll(m); }
    static int hash(Object k) { int h = k == null ? 0 : k.hashCode(); return h ^ (h >>> 16); }
    Node find(Object k) {
        if (tab == null) return null;
        int h = hash(k);
        for (Node e = tab[h & (tab.length - 1)]; e != null; e = e.next)
            if (e.h == h && (k == null ? e.k == null : (e.k == k || k.equals(e.k)))) return e;
        return null;
    }
    public int size() { return n; }
    public boolean isEmpty() { return n == 0; }
    public boolean containsKey(Object k) { return find(k) != null; }
    public V get(Object k) { Node e = find(k); if (e == null) return null; if (access) touch(e); return (V) e.v; }
    void touch(Node e) {
        if (tail == e) return;
        if (e.before != null) e.before.after = e.after; else head = e.after;
        if (e.after != null) e.after.before = e.before; else tail = e.before;
        e.before = tail; e.after = null; if (tail != null) tail.after = e; else head = e; tail = e; mod++;
    }
    public V put(K k, V v) {
        if (tab == null) { int c = thr > 0 ? thr : 16; tab = new Node[c]; thr = (int) (c * 0.75f); }
        int h = hash(k), i = h & (tab.length - 1);
        Node last = null;
        for (Node e = tab[i]; e != null; last = e, e = e.next)
            if (e.h == h && (k == null ? e.k == null : (e.k == k || k.equals(e.k)))) { V o = (V) e.v; e.v = v; if (access) touch(e); return o; }
        Node e = new Node(); e.k = k; e.v = v; e.h = h;
        if (last == null) tab[i] = e; else last.next = e;
        e.before = tail; if (tail != null) tail.after = e; else head = e; tail = e;
        n++; mod++;
        if (n > thr) resize();
        if (linked && head != null && removeEldestEntry((Map.Entry<K, V>) head)) remove(head.k);
        return null;
    }
    protected boolean removeEldestEntry(Map.Entry<K, V> eldest) { return false; }
    private void resize() {
        Node[] old = tab; int nc = old.length * 2;
        Node[] nt = new Node[nc]; Node[] ends = new Node[nc];
        for (int j = 0; j < old.length; j++) {
            for (Node e = old[j]; e != null; ) {
                Node nx = e.next; e.next = null; int i = e.h & (nc - 1);
                if (ends[i] == null) nt[i] = e; else ends[i].next = e;
                ends[i] = e; e = nx;
            }
        }
        tab = nt; thr = (int) (nc * 0.75f);
    }
    public V remove(Object k) {
        if (tab == null) return null;
        int h = hash(k), i = h & (tab.length - 1);
        Node p = null;
        for (Node e = tab[i]; e != null; p = e, e = e.next) {
            if (e.h == h && (k == null ? e.k == null : k.equals(e.k))) {
                if (p == null) tab[i] = e.next; else p.next = e.next;
                if (e.before != null) e.before.after = e.after; else head = e.after;
                if (e.after != null) e.after.before = e.before; else tail = e.before;
                n--; mod++; return (V) e.v;
            }
        }
        return null;
    }
    public void clear() { if (tab != null) for (int i = 0; i < tab.length; i++) tab[i] = null; head = tail = null; n = 0; mod++; }
    public boolean containsValue(Object v) { for (Node e = head; e != null; e = e.after) if (v == null ? e.v == null : v.equals(e.v)) return true; return false; }
    /* the nodes in iteration order */
    Node[] nodes() {
        Node[] r = new Node[n]; int c = 0;
        if (linked) { for (Node e = head; e != null; e = e.after) r[c++] = e; }
        else if (tab != null) for (int i = 0; i < tab.length; i++) for (Node e = tab[i]; e != null; e = e.next) r[c++] = e;
        return r;
    }
    class It implements Iterator {
        Node[] ns = nodes(); int i = 0; Node last; int exp = mod; int kind;
        It(int kind) { this.kind = kind; }
        public boolean hasNext() { return i < ns.length; }
        public Object next() {
            if (exp != mod) throw new ConcurrentModificationException();
            if (i >= ns.length) throw new NoSuchElementException();
            last = ns[i++]; return kind == 0 ? last.k : (kind == 1 ? last.v : (Object) last);
        }
        public void remove() {
            if (last == null) throw new IllegalStateException();
            if (exp != mod) throw new ConcurrentModificationException();
            HashMap.this.remove(last.k); last = null; exp = mod;
        }
    }
    public Set<K> keySet() {
        return new AbstractSet<K>() {
            public int size() { return n; }
            public boolean contains(Object o) { return containsKey(o); }
            public boolean remove(Object o) { if (!containsKey(o)) return false; HashMap.this.remove(o); return true; }
            public void clear() { HashMap.this.clear(); }
            public Iterator<K> iterator() { return (Iterator<K>) new It(0); }
        };
    }
    public Collection<V> values() {
        return new AbstractCollection<V>() {
            public int size() { return n; }
            public void clear() { HashMap.this.clear(); }
            public Iterator<V> iterator() { return (Iterator<V>) new It(1); }
        };
    }
    public Set<Map.Entry<K, V>> entrySet() {
        return new AbstractSet<Map.Entry<K, V>>() {
            public int size() { return n; }
            public void clear() { HashMap.this.clear(); }
            public Iterator<Map.Entry<K, V>> iterator() { return (Iterator<Map.Entry<K, V>>) new It(2); }
        };
    }
    public Object clone() { HashMap<K, V> m = new HashMap<K, V>(); m.putAll(this); return m; }
}
