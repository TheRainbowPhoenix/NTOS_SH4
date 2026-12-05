package java.util;
public class Vector<E> extends ArrayList<E> {
    public Vector() { super(); }
    public Vector(int cap) { super(cap); }
    public Vector(Collection<? extends E> c) { super(c); }
    public void addElement(E e) { add(e); }
    public E elementAt(int i) { return get(i); }
    public E firstElement() { if (n == 0) throw new NoSuchElementException(); return get(0); }
    public E lastElement() { if (n == 0) throw new NoSuchElementException(); return get(n - 1); }
    public void removeAllElements() { clear(); }
    public boolean removeElement(Object o) { return remove(o); }
    public void removeElementAt(int i) { remove(i); }
    public void insertElementAt(E e, int i) { add(i, e); }
    public void setElementAt(E e, int i) { set(i, e); }
    public void copyInto(Object[] r) { System.arraycopy(a, 0, r, 0, n); }
    public int capacity() { return a.length; }
    public Enumeration<E> elements() {
        return new Enumeration<E>() { int i = 0; public boolean hasMoreElements() { return i < n; } public E nextElement() { if (i >= n) throw new NoSuchElementException("Vector Enumeration"); return (E) a[i++]; } };
    }
}
