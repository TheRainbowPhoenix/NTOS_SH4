package java.util;
public class LinkedList<E> extends AbstractList<E> implements Deque<E>, java.io.Serializable {
    static class Node { Object v; Node prev, next; Node(Object v) { this.v = v; } }
    Node head, tail; int n;
    public LinkedList() { }
    public LinkedList(Collection<? extends E> c) { addAll(c); }
    public int size() { return n; }
    private Node node(int i) {
        if (i < 0 || i >= n) throw new IndexOutOfBoundsException("Index: " + i + ", Size: " + n);
        Node x;
        if (i < n / 2) { x = head; while (i-- > 0) x = x.next; } else { x = tail; for (int k = n - 1; k > i; k--) x = x.prev; }
        return x;
    }
    private void unlink(Node x) {
        if (x.prev != null) x.prev.next = x.next; else head = x.next;
        if (x.next != null) x.next.prev = x.prev; else tail = x.prev;
        n--; modCount++;
    }
    public void addFirst(E e) { Node x = new Node(e); x.next = head; if (head != null) head.prev = x; else tail = x; head = x; n++; modCount++; }
    public void addLast(E e) { Node x = new Node(e); x.prev = tail; if (tail != null) tail.next = x; else head = x; tail = x; n++; modCount++; }
    public boolean add(E e) { addLast(e); return true; }
    public void add(int i, E e) {
        if (i == n) { addLast(e); return; }
        if (i == 0) { addFirst(e); return; }
        Node s = node(i), x = new Node(e); x.prev = s.prev; x.next = s; s.prev.next = x; s.prev = x; n++; modCount++;
    }
    public E get(int i) { return (E) node(i).v; }
    public E set(int i, E e) { Node x = node(i); E o = (E) x.v; x.v = e; return o; }
    public E remove(int i) { Node x = node(i); unlink(x); return (E) x.v; }
    public E getFirst() { if (head == null) throw new NoSuchElementException(); return (E) head.v; }
    public E getLast() { if (tail == null) throw new NoSuchElementException(); return (E) tail.v; }
    public E removeFirst() { if (head == null) throw new NoSuchElementException(); Node x = head; unlink(x); return (E) x.v; }
    public E removeLast() { if (tail == null) throw new NoSuchElementException(); Node x = tail; unlink(x); return (E) x.v; }
    public boolean offerFirst(E e) { addFirst(e); return true; }
    public boolean offerLast(E e) { addLast(e); return true; }
    public boolean offer(E e) { addLast(e); return true; }
    public E poll() { return head == null ? null : removeFirst(); }
    public E pollFirst() { return poll(); }
    public E pollLast() { return tail == null ? null : removeLast(); }
    public E peek() { return head == null ? null : (E) head.v; }
    public E peekFirst() { return peek(); }
    public E peekLast() { return tail == null ? null : (E) tail.v; }
    public E element() { return getFirst(); }
    public E remove() { return removeFirst(); }
    public void push(E e) { addFirst(e); }
    public E pop() { return removeFirst(); }
    public void clear() { head = tail = null; n = 0; modCount++; }
    public boolean contains(Object o) { return indexOf(o) >= 0; }
    public int indexOf(Object o) { int i = 0; for (Node x = head; x != null; x = x.next, i++) if (o == null ? x.v == null : o.equals(x.v)) return i; return -1; }
    public boolean remove(Object o) { for (Node x = head; x != null; x = x.next) if (o == null ? x.v == null : o.equals(x.v)) { unlink(x); return true; } return false; }
    public Iterator<E> iterator() { return new Itr(); }
    private class Itr implements Iterator<E> {
        Node nx = head, last; int exp = modCount;
        public boolean hasNext() { return nx != null; }
        public E next() {
            if (exp != modCount) throw new ConcurrentModificationException();
            if (nx == null) throw new NoSuchElementException();
            last = nx; nx = nx.next; return (E) last.v;
        }
        public void remove() {
            if (last == null) throw new IllegalStateException();
            if (exp != modCount) throw new ConcurrentModificationException();
            unlink(last); last = null; exp = modCount;
        }
    }
    public Iterator<E> descendingIterator() {
        return new Iterator<E>() {
            Node nx = tail, last;
            public boolean hasNext() { return nx != null; }
            public E next() { if (nx == null) throw new NoSuchElementException(); last = nx; nx = nx.prev; return (E) last.v; }
            public void remove() { if (last == null) throw new IllegalStateException(); unlink(last); last = null; }
        };
    }
    public Object clone() { return new LinkedList<E>(this); }
}
