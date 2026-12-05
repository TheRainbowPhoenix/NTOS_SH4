package java.util;
public abstract class AbstractCollection<E> implements Collection<E> {
    public abstract Iterator<E> iterator();
    public abstract int size();
    public boolean isEmpty() { return size() == 0; }
    public boolean contains(Object o) {
        Iterator<E> it = iterator();
        while (it.hasNext()) { E e = it.next(); if (o == null ? e == null : o.equals(e)) return true; }
        return false;
    }
    public Object[] toArray() {
        Object[] r = new Object[size()]; Iterator<E> it = iterator(); int i = 0;
        while (it.hasNext()) r[i++] = it.next();
        return r;
    }
    public <T> T[] toArray(T[] a) {
        int n = size();
        if (a.length < n) a = (T[]) Jvm.newArrayLike(a, n);
        Iterator<E> it = iterator(); int i = 0;
        while (it.hasNext()) a[i++] = (T) it.next();
        if (a.length > n) a[n] = null;
        return a;
    }
    public boolean add(E e) { throw new UnsupportedOperationException(); }
    public boolean remove(Object o) {
        Iterator<E> it = iterator();
        while (it.hasNext()) { E e = it.next(); if (o == null ? e == null : o.equals(e)) { it.remove(); return true; } }
        return false;
    }
    public void clear() { Iterator<E> it = iterator(); while (it.hasNext()) { it.next(); it.remove(); } }
    public boolean addAll(Collection<? extends E> c) {
        boolean ch = false; Iterator<? extends E> it = c.iterator();
        while (it.hasNext()) if (add(it.next())) ch = true;
        return ch;
    }
    public boolean containsAll(Collection<?> c) {
        Iterator<?> it = c.iterator();
        while (it.hasNext()) if (!contains(it.next())) return false;
        return true;
    }
    public boolean removeAll(Collection<?> c) {
        boolean ch = false; Iterator<E> it = iterator();
        while (it.hasNext()) if (c.contains(it.next())) { it.remove(); ch = true; }
        return ch;
    }
    public boolean retainAll(Collection<?> c) {
        boolean ch = false; Iterator<E> it = iterator();
        while (it.hasNext()) if (!c.contains(it.next())) { it.remove(); ch = true; }
        return ch;
    }
    public String toString() {
        Iterator<E> it = iterator();
        if (!it.hasNext()) return "[]";
        StringBuffer sb = new StringBuffer(); sb.append('[');
        for (;;) {
            E e = it.next(); sb.append(e == this ? "(this Collection)" : String.valueOf(e));
            if (!it.hasNext()) return sb.append(']').toString();
            sb.append(',').append(' ');
        }
    }
}
