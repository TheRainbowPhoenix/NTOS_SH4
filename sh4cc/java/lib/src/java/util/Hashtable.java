package java.util;
/* the JDK's Hashtable order: buckets from the last to the first, new entries first in a chain */
public class Hashtable<K, V> extends AbstractMap<K, V> implements Map<K, V>, Cloneable, java.io.Serializable {
    static class E implements Map.Entry {
        public Object getKey() { return k; } public Object getValue() { return v; } public Object setValue(Object nv) { Object o = v; v = nv; return o; }
        public boolean equals(Object o) { if (!(o instanceof Map.Entry)) return false; Map.Entry x = (Map.Entry) o; return k.equals(x.getKey()) && (v == null ? x.getValue() == null : v.equals(x.getValue())); }
        public int hashCode() { return h ^ (v == null ? 0 : v.hashCode()); }
        public String toString() { return String.valueOf(k) + "=" + String.valueOf(v); }
        int h; Object k, v; E next; }
    E[] tab; int n, thr, mod;
    public Hashtable() { this(11); }
    public Hashtable(int cap) { if (cap < 0) throw new IllegalArgumentException("Illegal Capacity: " + cap); if (cap == 0) cap = 1; tab = new E[cap]; thr = (int) (cap * 0.75f); }
    public Hashtable(Map<? extends K, ? extends V> m) { this(Math.max(2 * m.size(), 11)); putAll(m); }
    public int size() { return n; }
    public boolean isEmpty() { return n == 0; }
    E find(Object k) { int h = k.hashCode(); for (E e = tab[(h & 0x7FFFFFFF) % tab.length]; e != null; e = e.next) if (e.h == h && e.k.equals(k)) return e; return null; }
    public boolean containsKey(Object k) { return find(k) != null; }
    public boolean contains(Object v) { return containsValue(v); }
    public boolean containsValue(Object v) { if (v == null) throw new NullPointerException(); for (int i = tab.length - 1; i >= 0; i--) for (E e = tab[i]; e != null; e = e.next) if (v.equals(e.v)) return true; return false; }
    public V get(Object k) { E e = find(k); return e == null ? null : (V) e.v; }
    public V put(K k, V v) {
        if (v == null) throw new NullPointerException();
        E e = find(k); if (e != null) { V o = (V) e.v; e.v = v; return o; }
        if (n >= thr) rehash();
        e = new E(); e.k = k; e.v = v; e.h = k.hashCode();
        int i = (e.h & 0x7FFFFFFF) % tab.length; e.next = tab[i]; tab[i] = e; n++; mod++; return null;
    }
    private void rehash() {
        E[] old = tab; int nc = old.length * 2 + 1; E[] nt = new E[nc];
        for (int i = old.length; i-- > 0; ) for (E e = old[i]; e != null; ) { E nx = e.next; int j = (e.h & 0x7FFFFFFF) % nc; e.next = nt[j]; nt[j] = e; e = nx; }
        tab = nt; thr = (int) (nc * 0.75f);
    }
    public V remove(Object k) {
        int h = k.hashCode(), i = (h & 0x7FFFFFFF) % tab.length; E p = null;
        for (E e = tab[i]; e != null; p = e, e = e.next) if (e.h == h && e.k.equals(k)) { if (p == null) tab[i] = e.next; else p.next = e.next; n--; mod++; return (V) e.v; }
        return null;
    }
    public void clear() { for (int i = 0; i < tab.length; i++) tab[i] = null; n = 0; mod++; }
    E[] nodes() { E[] r = new E[n]; int c = 0; for (int i = tab.length - 1; i >= 0; i--) for (E e = tab[i]; e != null; e = e.next) r[c++] = e; return r; }
    class It implements Iterator, Enumeration {
        E[] ns = nodes(); int i = 0; E last; int exp = mod; int kind;
        It(int kind) { this.kind = kind; }
        public boolean hasNext() { return i < ns.length; }
        public boolean hasMoreElements() { return hasNext(); }
        public Object nextElement() { return next(); }
        public Object next() {
            if (exp != mod) throw new ConcurrentModificationException();
            if (i >= ns.length) throw new NoSuchElementException("Hashtable Enumerator");
            last = ns[i++]; return kind == 0 ? last.k : (kind == 1 ? last.v : (Object) last);
        }
        public void remove() { if (last == null) throw new IllegalStateException(); Hashtable.this.remove(last.k); last = null; exp = mod; }
    }
    public Enumeration<K> keys() { return (Enumeration<K>) new It(0); }
    public Enumeration<V> elements() { return (Enumeration<V>) new It(1); }
    public Set<K> keySet() { return new AbstractSet<K>() { public int size() { return n; } public boolean contains(Object o) { return containsKey(o); } public void clear() { Hashtable.this.clear(); } public Iterator<K> iterator() { return (Iterator<K>) new It(0); } }; }
    public Collection<V> values() { return new AbstractCollection<V>() { public int size() { return n; } public void clear() { Hashtable.this.clear(); } public Iterator<V> iterator() { return (Iterator<V>) new It(1); } }; }
    public Set<Map.Entry<K, V>> entrySet() { return new AbstractSet<Map.Entry<K, V>>() { public int size() { return n; } public void clear() { Hashtable.this.clear(); } public Iterator<Map.Entry<K, V>> iterator() { return (Iterator<Map.Entry<K, V>>) new It(2); } }; }
}
