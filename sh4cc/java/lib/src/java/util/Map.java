package java.util;
public interface Map<K, V> {
    interface Entry<K, V> { K getKey(); V getValue(); V setValue(V v); }
    int size(); boolean isEmpty(); boolean containsKey(Object k); boolean containsValue(Object v); V get(Object k); V put(K k, V v); V remove(Object k); void clear();
    void putAll(Map<? extends K, ? extends V> m);
    Collection<V> values(); Set<K> keySet(); Set<Map.Entry<K, V>> entrySet();
}
