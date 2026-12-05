package java.util;
public abstract class AbstractMap<K, V> implements Map<K, V> {
    public abstract Set<Map.Entry<K, V>> entrySet();
    public int size() { return entrySet().size(); }
    public boolean isEmpty() { return size() == 0; }
    public boolean containsKey(Object k) { Iterator<Map.Entry<K, V>> it = entrySet().iterator(); while (it.hasNext()) { Map.Entry<K, V> e = it.next(); if (k == null ? e.getKey() == null : k.equals(e.getKey())) return true; } return false; }
    public boolean containsValue(Object v) { Iterator<Map.Entry<K, V>> it = entrySet().iterator(); while (it.hasNext()) { Map.Entry<K, V> e = it.next(); if (v == null ? e.getValue() == null : v.equals(e.getValue())) return true; } return false; }
    public V get(Object k) { Iterator<Map.Entry<K, V>> it = entrySet().iterator(); while (it.hasNext()) { Map.Entry<K, V> e = it.next(); if (k == null ? e.getKey() == null : k.equals(e.getKey())) return e.getValue(); } return null; }
    public V put(K k, V v) { throw new UnsupportedOperationException(); }
    public V remove(Object k) { Iterator<Map.Entry<K, V>> it = entrySet().iterator(); while (it.hasNext()) { Map.Entry<K, V> e = it.next(); if (k == null ? e.getKey() == null : k.equals(e.getKey())) { V v = e.getValue(); it.remove(); return v; } } return null; }
    public void clear() { entrySet().clear(); }
    public void putAll(Map<? extends K, ? extends V> m) { Iterator it = m.entrySet().iterator(); while (it.hasNext()) { Map.Entry<K, V> e = (Map.Entry<K, V>) it.next(); put(e.getKey(), e.getValue()); } }
    public Set<K> keySet() {
        final AbstractMap<K, V> m = this;
        return new AbstractSet<K>() {
            public int size() { return m.size(); }
            public boolean contains(Object o) { return m.containsKey(o); }
            public Iterator<K> iterator() {
                final Iterator<Map.Entry<K, V>> it = m.entrySet().iterator();
                return new Iterator<K>() { public boolean hasNext() { return it.hasNext(); } public K next() { return it.next().getKey(); } public void remove() { it.remove(); } };
            }
        };
    }
    public Collection<V> values() {
        final AbstractMap<K, V> m = this;
        return new AbstractCollection<V>() {
            public int size() { return m.size(); }
            public Iterator<V> iterator() {
                final Iterator<Map.Entry<K, V>> it = m.entrySet().iterator();
                return new Iterator<V>() { public boolean hasNext() { return it.hasNext(); } public V next() { return it.next().getValue(); } public void remove() { it.remove(); } };
            }
        };
    }
    public boolean equals(Object o) {
        if (o == this) return true;
        if (!(o instanceof Map)) return false;
        Map<K, V> m = (Map<K, V>) o;
        if (m.size() != size()) return false;
        Iterator<Map.Entry<K, V>> it = entrySet().iterator();
        while (it.hasNext()) {
            Map.Entry<K, V> e = it.next(); K k = e.getKey(); V v = e.getValue();
            if (v == null) { if (!(m.get(k) == null && m.containsKey(k))) return false; } else if (!v.equals(m.get(k))) return false;
        }
        return true;
    }
    public int hashCode() { int h = 0; Iterator<Map.Entry<K, V>> it = entrySet().iterator(); while (it.hasNext()) h += it.next().hashCode(); return h; }
    public String toString() {
        Iterator<Map.Entry<K, V>> it = entrySet().iterator();
        if (!it.hasNext()) return "{}";
        StringBuffer sb = new StringBuffer(); sb.append('{');
        for (;;) {
            Map.Entry<K, V> e = it.next(); K k = e.getKey(); V v = e.getValue();
            sb.append(k == this ? "(this Map)" : String.valueOf(k)).append('=').append(v == this ? "(this Map)" : String.valueOf(v));
            if (!it.hasNext()) return sb.append('}').toString();
            sb.append(',').append(' ');
        }
    }
    public static class SimpleEntry<K, V> implements Map.Entry<K, V> {
        K k; V v;
        public SimpleEntry(K k, V v) { this.k = k; this.v = v; }
        public K getKey() { return k; } public V getValue() { return v; } public V setValue(V nv) { V o = v; v = nv; return o; }
        public boolean equals(Object o) { if (!(o instanceof Map.Entry)) return false; Map.Entry x = (Map.Entry) o; return (k == null ? x.getKey() == null : k.equals(x.getKey())) && (v == null ? x.getValue() == null : v.equals(x.getValue())); }
        public int hashCode() { return (k == null ? 0 : k.hashCode()) ^ (v == null ? 0 : v.hashCode()); }
        public String toString() { return String.valueOf(k) + "=" + String.valueOf(v); }
    }
}
