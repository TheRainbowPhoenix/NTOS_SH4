package java.util;
public class ArrayList<E> extends AbstractList<E> implements List<E>, java.io.Serializable {
    Object[] a; int n;
    public ArrayList() { a = new Object[10]; }
    public ArrayList(int cap) { if (cap < 0) throw new IllegalArgumentException("Illegal Capacity: " + cap); a = new Object[cap < 4 ? 4 : cap]; }
    public ArrayList(Collection<? extends E> c) { a = new Object[c.size() + 4]; addAll(c); }
    private void grow() { if (n == a.length) { Object[] b = new Object[a.length * 2 + 2]; System.arraycopy(a, 0, b, 0, n); a = b; } }
    private void chk(int i) { if (i < 0 || i >= n) throw new IndexOutOfBoundsException("Index " + i + " out of bounds for length " + n); }
    public int size() { return n; }
    public boolean isEmpty() { return n == 0; }
    public boolean add(E e) { grow(); a[n++] = e; modCount++; return true; }
    public void add(int i, E e) {
        if (i < 0 || i > n) throw new IndexOutOfBoundsException("Index: " + i + ", Size: " + n);
        grow(); System.arraycopy(a, i, a, i + 1, n - i); a[i] = e; n++; modCount++;
    }
    public E get(int i) { chk(i); return (E) a[i]; }
    public E set(int i, E e) { chk(i); E o = (E) a[i]; a[i] = e; return o; }
    public E remove(int i) {
        chk(i); E o = (E) a[i];
        System.arraycopy(a, i + 1, a, i, n - i - 1); a[--n] = null; modCount++; return o;
    }
    public boolean remove(Object o) { int i = indexOf(o); if (i < 0) return false; remove(i); return true; }
    public int indexOf(Object o) { for (int i = 0; i < n; i++) if (o == null ? a[i] == null : o.equals(a[i])) return i; return -1; }
    public int lastIndexOf(Object o) { for (int i = n - 1; i >= 0; i--) if (o == null ? a[i] == null : o.equals(a[i])) return i; return -1; }
    public boolean contains(Object o) { return indexOf(o) >= 0; }
    public void clear() { for (int i = 0; i < n; i++) a[i] = null; n = 0; modCount++; }
    public Object[] toArray() { Object[] r = new Object[n]; System.arraycopy(a, 0, r, 0, n); return r; }
    public void ensureCapacity(int c) { if (c > a.length) { Object[] b = new Object[c]; System.arraycopy(a, 0, b, 0, n); a = b; } }
    public void trimToSize() { }
    public Iterator<E> iterator() { return new Itr(); }
    private class Itr implements Iterator<E> {
        int cur = 0, last = -1, exp = modCount;
        public boolean hasNext() { return cur != n; }
        public E next() {
            if (modCount != exp) throw new ConcurrentModificationException();
            if (cur >= n) throw new NoSuchElementException();
            last = cur; return (E) a[cur++];
        }
        public void remove() {
            if (last < 0) throw new IllegalStateException();
            if (modCount != exp) throw new ConcurrentModificationException();
            ArrayList.this.remove(last); cur = last; last = -1; exp = modCount;
        }
    }
    public Object clone() { return new ArrayList<E>(this); }
}
