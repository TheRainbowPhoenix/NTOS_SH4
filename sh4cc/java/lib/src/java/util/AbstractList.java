package java.util;
public abstract class AbstractList<E> extends AbstractCollection<E> implements List<E> {
    protected int modCount;
    public abstract E get(int i);
    public E set(int i, E e) { throw new UnsupportedOperationException(); }
    public void add(int i, E e) { throw new UnsupportedOperationException(); }
    public E remove(int i) { throw new UnsupportedOperationException(); }
    public boolean add(E e) { add(size(), e); return true; }
    public int indexOf(Object o) { int n = size(); for (int i = 0; i < n; i++) { E e = get(i); if (o == null ? e == null : o.equals(e)) return i; } return -1; }
    public int lastIndexOf(Object o) { for (int i = size() - 1; i >= 0; i--) { E e = get(i); if (o == null ? e == null : o.equals(e)) return i; } return -1; }
    public boolean addAll(int i, Collection<? extends E> c) { Iterator<? extends E> it = c.iterator(); boolean ch = false; while (it.hasNext()) { add(i++, it.next()); ch = true; } return ch; }
    public void clear() { for (int i = size() - 1; i >= 0; i--) remove(i); }
    public Iterator<E> iterator() { return listIterator(0); }
    public ListIterator<E> listIterator() { return listIterator(0); }
    public ListIterator<E> listIterator(final int start) {
        if (start < 0 || start > size()) throw new IndexOutOfBoundsException("Index: " + start);
        return new ListIterator<E>() {
            int cur = start, last = -1, exp = modCount;
            public boolean hasNext() { return cur != size(); }
            public E next() {
                if (modCount != exp) throw new ConcurrentModificationException();
                if (cur >= size()) throw new NoSuchElementException();
                last = cur; return get(cur++);
            }
            public boolean hasPrevious() { return cur != 0; }
            public E previous() {
                if (modCount != exp) throw new ConcurrentModificationException();
                if (cur <= 0) throw new NoSuchElementException();
                cur--; last = cur; return get(cur);
            }
            public int nextIndex() { return cur; }
            public int previousIndex() { return cur - 1; }
            public void remove() {
                if (last < 0) throw new IllegalStateException();
                if (modCount != exp) throw new ConcurrentModificationException();
                AbstractList.this.remove(last); if (last < cur) cur--; last = -1; exp = modCount;
            }
            public void set(E e) { if (last < 0) throw new IllegalStateException(); AbstractList.this.set(last, e); }
            public void add(E e) { AbstractList.this.add(cur++, e); last = -1; exp = modCount; }
        };
    }
    public List<E> subList(int from, int to) {
        if (from < 0 || to > size() || from > to) throw new IndexOutOfBoundsException("fromIndex: " + from + ", toIndex: " + to);
        return new SubList<E>(this, from, to);
    }
    static class SubList<E> extends AbstractList<E> {
        AbstractList<E> p; int off, n;
        SubList(AbstractList<E> p, int from, int to) { this.p = p; off = from; n = to - from; }
        public int size() { return n; }
        public E get(int i) { if (i < 0 || i >= n) throw new IndexOutOfBoundsException("Index: " + i + ", Size: " + n); return p.get(off + i); }
        public E set(int i, E e) { if (i < 0 || i >= n) throw new IndexOutOfBoundsException("Index: " + i + ", Size: " + n); return p.set(off + i, e); }
        public void add(int i, E e) { p.add(off + i, e); n++; modCount++; }
        public E remove(int i) { E r = p.remove(off + i); n--; modCount++; return r; }
    }
    public boolean equals(Object o) {
        if (o == this) return true;
        if (!(o instanceof List)) return false;
        List l = (List) o; int n = size(); if (l.size() != n) return false;
        for (int i = 0; i < n; i++) { Object x = l.get(i); E y = get(i); if (y == null ? x != null : !y.equals(x)) return false; }
        return true;
    }
    public int hashCode() { int h = 1; int n = size(); for (int i = 0; i < n; i++) { E e = get(i); h = 31 * h + (e == null ? 0 : e.hashCode()); } return h; }
}
