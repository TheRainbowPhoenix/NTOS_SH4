import java.util.*;

public class T05Generics {
    static class Box<T> {
        private T value;
        Box(T v) { value = v; }
        T get() { return value; }
        void set(T v) { value = v; }
        <R> Box<R> map(Fn<T, R> f) { return new Box<R>(f.apply(value)); }
    }
    interface Fn<A, B> { B apply(A a); }
    static class Pair<K extends Comparable<K>, V> implements Comparable<Pair<K, V>> {
        K key; V val;
        Pair(K k, V v) { key = k; val = v; }
        public int compareTo(Pair<K, V> o) { return key.compareTo(o.key); }
        public String toString() { return key + "=" + val; }
    }
    static <T extends Comparable<T>> T max(List<T> xs) {
        T best = xs.get(0);
        for (T x : xs) if (x.compareTo(best) > 0) best = x;
        return best;
    }
    static <T> void swap(T[] a, int i, int j) { T t = a[i]; a[i] = a[j]; a[j] = t; }
    static double total(List<? extends Number> xs) { double s = 0; for (Number n : xs) s += n.doubleValue(); return s; }

    public static void main(String[] args) {
        Box<String> b = new Box<String>("hello");
        String s = b.get();
        b.set(s + "!");
        System.out.println(b.get().length() + " " + b.get());
        Box<Integer> bi = new Box<Integer>(41);
        int n = bi.get() + 1;
        System.out.println(n);
        Box<Integer> len = b.map(new Fn<String, Integer>() { public Integer apply(String x) { return x.length(); } });
        System.out.println(len.get() * 2);
        List<String> names = new ArrayList<String>();
        names.add("carol"); names.add("alice"); names.add("bob");
        Collections.sort(names);
        System.out.println(names + " " + names.size() + " " + max(names));
        List<Integer> nums = new ArrayList<Integer>();
        for (int i = 1; i <= 5; i++) nums.add(i * i);
        int sum = 0;
        for (int x : nums) sum += x;
        System.out.println(sum + " " + max(nums) + " " + total(nums));
        Map<String, Integer> counts = new HashMap<String, Integer>();
        String[] words = "the quick the lazy the dog quick".split(" ");
        for (String w : words) { Integer c = counts.get(w); counts.put(w, c == null ? 1 : c + 1); }
        List<String> keys = new ArrayList<String>(counts.keySet());
        Collections.sort(keys);
        for (String k : keys) System.out.print(k + ":" + counts.get(k) + " ");
        System.out.println();
        String[] arr = {"x", "y", "z"};
        swap(arr, 0, 2);
        System.out.println(arr[0] + arr[1] + arr[2]);
        List<Pair<String, Integer>> ps = new ArrayList<Pair<String, Integer>>();
        ps.add(new Pair<String, Integer>("b", 2)); ps.add(new Pair<String, Integer>("a", 1));
        Collections.sort(ps);
        System.out.println(ps);
        StringBuffer sb = new StringBuffer();
        for (Map.Entry<String, Integer> e : counts.entrySet()) sb.append(e.getKey()).append('=').append(e.getValue()).append(';');
        System.out.println(sb + " " + counts.containsValue(new Integer(2)) + " " + counts.entrySet().size());
        Iterator<String> it = names.iterator();
        while (it.hasNext()) { String x = it.next(); if (x.startsWith("a")) System.out.println("found " + x); }
    }
}
