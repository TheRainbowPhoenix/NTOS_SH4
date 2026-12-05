package java.util;
public class PriorityQueue<E> extends AbstractCollection<E> implements Queue<E> {
    Object[] q = new Object[11]; int n; Comparator<? super E> cmp;
    public PriorityQueue() { }
    public PriorityQueue(int cap) { if (cap < 1) throw new IllegalArgumentException(); q = new Object[cap]; }
    public PriorityQueue(Comparator<? super E> c) { cmp = c; }
    public PriorityQueue(int cap, Comparator<? super E> c) { this(cap); cmp = c; }
    public PriorityQueue(Collection<? extends E> c) { addAll(c); }
    private int compare(Object a, Object b) { return cmp != null ? cmp.compare((E) a, (E) b) : ((Comparable) a).compareTo(b); }
    public int size() { return n; }
    public boolean add(E e) { return offer(e); }
    public boolean offer(E e) {
        if (e == null) throw new NullPointerException();
        if (n >= q.length) { Object[] b = new Object[q.length < 64 ? q.length * 2 + 2 : q.length + (q.length >> 1)]; System.arraycopy(q, 0, b, 0, n); q = b; }
        int k = n++;
        while (k > 0) { int p = (k - 1) >>> 1; Object o = q[p]; if (compare(e, o) >= 0) break; q[k] = o; k = p; }
        q[k] = e; return true;
    }
    public E peek() { return n == 0 ? null : (E) q[0]; }
    public E element() { if (n == 0) throw new NoSuchElementException(); return (E) q[0]; }
    public E poll() {
        if (n == 0) return null;
        E r = (E) q[0]; Object x = q[--n]; q[n] = null;
        if (n > 0) siftDown(0, x);
        return r;
    }
    public E remove() { if (n == 0) throw new NoSuchElementException(); return poll(); }
    private void siftDown(int k, Object x) {
        int half = n >>> 1;
        while (k < half) {
            int c = 2 * k + 1; Object o = q[c]; int r = c + 1;
            if (r < n && compare(o, q[r]) > 0) o = q[c = r];
            if (compare(x, o) <= 0) break;
            q[k] = o; k = c;
        }
        q[k] = x;
    }
    private void siftUp(int k, Object x) {
        while (k > 0) { int p = (k - 1) >>> 1; Object o = q[p]; if (compare(x, o) >= 0) break; q[k] = o; k = p; }
        q[k] = x;
    }
    private void removeAt(int i) {
        n--;
        if (n == i) { q[i] = null; return; }
        Object moved = q[n]; q[n] = null;
        siftDown(i, moved);
        if (q[i] == moved) siftUp(i, moved);
    }
    public boolean remove(Object o) { for (int i = 0; i < n; i++) if (o.equals(q[i])) { removeAt(i); return true; } return false; }
    public void clear() { for (int i = 0; i < n; i++) q[i] = null; n = 0; }
    public Comparator<? super E> comparator() { return cmp; }
    public Iterator<E> iterator() {
        return new Iterator<E>() {
            int i = 0, last = -1;
            public boolean hasNext() { return i < n; }
            public E next() { if (i >= n) throw new NoSuchElementException(); last = i; return (E) q[i++]; }
            public void remove() { if (last < 0) throw new IllegalStateException(); removeAt(last); i = last; last = -1; }
        };
    }
}
