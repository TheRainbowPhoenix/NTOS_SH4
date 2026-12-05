package java.util;
public class ArrayDeque<E> extends AbstractCollection<E> implements Deque<E> {
    Object[] a; int h, n;
    public ArrayDeque() { a = new Object[16]; }
    public ArrayDeque(int cap) { a = new Object[cap < 8 ? 8 : cap + 1]; }
    public ArrayDeque(Collection<? extends E> c) { a = new Object[c.size() + 8]; addAll(c); }
    private void grow() { if (n == a.length) { Object[] b = new Object[a.length * 2]; for (int i = 0; i < n; i++) b[i] = a[(h + i) % a.length]; a = b; h = 0; } }
    public int size() { return n; }
    public void addFirst(E e) { if (e == null) throw new NullPointerException(); grow(); h = (h + a.length - 1) % a.length; a[h] = e; n++; }
    public void addLast(E e) { if (e == null) throw new NullPointerException(); grow(); a[(h + n) % a.length] = e; n++; }
    public boolean add(E e) { addLast(e); return true; }
    public boolean offerFirst(E e) { addFirst(e); return true; }
    public boolean offerLast(E e) { addLast(e); return true; }
    public boolean offer(E e) { addLast(e); return true; }
    public E pollFirst() { if (n == 0) return null; E e = (E) a[h]; a[h] = null; h = (h + 1) % a.length; n--; return e; }
    public E pollLast() { if (n == 0) return null; int i = (h + n - 1) % a.length; E e = (E) a[i]; a[i] = null; n--; return e; }
    public E removeFirst() { E e = pollFirst(); if (e == null) throw new NoSuchElementException(); return e; }
    public E removeLast() { E e = pollLast(); if (e == null) throw new NoSuchElementException(); return e; }
    public E poll() { return pollFirst(); }
    public E remove() { return removeFirst(); }
    public E peekFirst() { return n == 0 ? null : (E) a[h]; }
    public E peekLast() { return n == 0 ? null : (E) a[(h + n - 1) % a.length]; }
    public E peek() { return peekFirst(); }
    public E getFirst() { if (n == 0) throw new NoSuchElementException(); return peekFirst(); }
    public E getLast() { if (n == 0) throw new NoSuchElementException(); return peekLast(); }
    public E element() { return getFirst(); }
    public void push(E e) { addFirst(e); }
    public E pop() { return removeFirst(); }
    public void clear() { for (int i = 0; i < a.length; i++) a[i] = null; h = n = 0; }
    private void removeAt(int k) { for (int i = k; i < n - 1; i++) a[(h + i) % a.length] = a[(h + i + 1) % a.length]; a[(h + n - 1) % a.length] = null; n--; }
    public Iterator<E> iterator() {
        return new Iterator<E>() {
            int i = 0, last = -1;
            public boolean hasNext() { return i < n; }
            public E next() { if (i >= n) throw new NoSuchElementException(); last = i; return (E) a[(h + i++) % a.length]; }
            public void remove() { if (last < 0) throw new IllegalStateException(); removeAt(last); i = last; last = -1; }
        };
    }
    public Iterator<E> descendingIterator() {
        return new Iterator<E>() {
            int i = n - 1, last = -1;
            public boolean hasNext() { return i >= 0; }
            public E next() { if (i < 0) throw new NoSuchElementException(); last = i; return (E) a[(h + i--) % a.length]; }
            public void remove() { if (last < 0) throw new IllegalStateException(); removeAt(last); last = -1; }
        };
    }
}
