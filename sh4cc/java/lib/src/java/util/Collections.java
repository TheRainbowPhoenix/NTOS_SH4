package java.util;
public class Collections {
    private Collections() { }
    public static void sort(List l) { sort(l, null); }
    public static void sort(List l, Comparator c) { Object[] a = l.toArray(); Arrays.sort(a, c); for (int i = 0; i < a.length; i++) l.set(i, a[i]); }
    public static void reverse(List l) { for (int i = 0, j = l.size() - 1; i < j; i++, j--) { Object t = l.get(i); l.set(i, l.get(j)); l.set(j, t); } }
    public static void swap(List l, int i, int j) { Object t = l.get(i); l.set(i, l.get(j)); l.set(j, t); }
    public static Object max(Collection c) { return max(c, null); }
    public static Object min(Collection c) { return min(c, null); }
    public static Object max(Collection c, Comparator cmp) { Iterator it = c.iterator(); Object m = it.next(); while (it.hasNext()) { Object o = it.next(); if ((cmp != null ? cmp.compare(o, m) : ((Comparable) o).compareTo(m)) > 0) m = o; } return m; }
    public static Object min(Collection c, Comparator cmp) { Iterator it = c.iterator(); Object m = it.next(); while (it.hasNext()) { Object o = it.next(); if ((cmp != null ? cmp.compare(o, m) : ((Comparable) o).compareTo(m)) < 0) m = o; } return m; }
    public static void shuffle(List l) { shuffle(l, new Random()); }
    public static void shuffle(List l, Random r) { for (int i = l.size(); i > 1; i--) swap(l, i - 1, r.nextInt(i)); }
    public static void fill(List l, Object o) { for (int i = 0; i < l.size(); i++) l.set(i, o); }
    public static void copy(List dst, List src) { if (src.size() > dst.size()) throw new IndexOutOfBoundsException("Source does not fit in dest"); for (int i = 0; i < src.size(); i++) dst.set(i, src.get(i)); }
    public static int binarySearch(List l, Object k) { return binarySearch(l, k, null); }
    public static int binarySearch(List l, Object k, Comparator c) { int lo = 0, hi = l.size() - 1; while (lo <= hi) { int m = (lo + hi) >>> 1; Object o = l.get(m); int r = c != null ? c.compare(o, k) : ((Comparable) o).compareTo(k); if (r < 0) lo = m + 1; else if (r > 0) hi = m - 1; else return m; } return -(lo + 1); }
    public static int frequency(Collection c, Object o) { int n = 0; Iterator it = c.iterator(); while (it.hasNext()) { Object x = it.next(); if (o == null ? x == null : o.equals(x)) n++; } return n; }
    public static boolean addAll(Collection c, Object[] a) { boolean ch = false; for (int i = 0; i < a.length; i++) if (c.add(a[i])) ch = true; return ch; }
    public static List emptyList() { return unmodifiableList(new ArrayList()); }
    public static Set emptySet() { return unmodifiableSet(new HashSet()); }
    public static Map emptyMap() { return unmodifiableMap(new HashMap()); }
    public static List singletonList(Object o) { ArrayList l = new ArrayList(); l.add(o); return unmodifiableList(l); }
    public static Set singleton(Object o) { HashSet s = new HashSet(); s.add(o); return unmodifiableSet(s); }
    public static Map singletonMap(Object k, Object v) { HashMap m = new HashMap(); m.put(k, v); return unmodifiableMap(m); }
    public static List nCopies(int n, Object o) { ArrayList l = new ArrayList(); for (int i = 0; i < n; i++) l.add(o); return unmodifiableList(l); }
    public static Comparator reverseOrder() { return new Comparator() { public int compare(Object a, Object b) { return ((Comparable) b).compareTo(a); } }; }
    public static Comparator reverseOrder(final Comparator c) { if (c == null) return reverseOrder(); return new Comparator() { public int compare(Object a, Object b) { return c.compare(b, a); } }; }
    public static List unmodifiableList(final List l) {
        return new AbstractList() {
            public int size() { return l.size(); } public Object get(int i) { return l.get(i); }
            public Iterator iterator() { final Iterator it = l.iterator(); return new Iterator() { public boolean hasNext() { return it.hasNext(); } public Object next() { return it.next(); } public void remove() { throw new UnsupportedOperationException(); } }; }
        };
    }
    public static Collection unmodifiableCollection(final Collection c) {
        return new AbstractCollection() {
            public int size() { return c.size(); } public boolean contains(Object o) { return c.contains(o); }
            public Iterator iterator() { final Iterator it = c.iterator(); return new Iterator() { public boolean hasNext() { return it.hasNext(); } public Object next() { return it.next(); } public void remove() { throw new UnsupportedOperationException(); } }; }
        };
    }
    public static Set unmodifiableSet(final Set s) {
        return new AbstractSet() {
            public int size() { return s.size(); } public boolean contains(Object o) { return s.contains(o); }
            public Iterator iterator() { final Iterator it = s.iterator(); return new Iterator() { public boolean hasNext() { return it.hasNext(); } public Object next() { return it.next(); } public void remove() { throw new UnsupportedOperationException(); } }; }
        };
    }
    public static Map unmodifiableMap(final Map m) {
        return new AbstractMap() {
            public int size() { return m.size(); } public Object get(Object k) { return m.get(k); } public boolean containsKey(Object k) { return m.containsKey(k); }
            public Set entrySet() { return unmodifiableSet(m.entrySet()); }
        };
    }
    public static List synchronizedList(List l) { return l; }
    public static Map synchronizedMap(Map m) { return m; }
    public static Set synchronizedSet(Set s) { return s; }
    public static Collection synchronizedCollection(Collection c) { return c; }
}
