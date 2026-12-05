package java.util;
public class Stack<E> extends Vector<E> {
    public E push(E e) { add(e); return e; }
    public E pop() { if (n == 0) throw new EmptyStackException(); return remove(n - 1); }
    public E peek() { if (n == 0) throw new EmptyStackException(); return get(n - 1); }
    public boolean empty() { return n == 0; }
    public int search(Object o) { int i = lastIndexOf(o); return i >= 0 ? n - i : -1; }
}
