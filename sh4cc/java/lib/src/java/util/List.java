package java.util;
public interface List<E> extends Collection<E> {
    E get(int i); E set(int i, E e); void add(int i, E e); E remove(int i); int indexOf(Object o); int lastIndexOf(Object o);
    boolean addAll(int i, Collection<? extends E> c); ListIterator<E> listIterator(); ListIterator<E> listIterator(int i);
    List<E> subList(int from, int to);
}
