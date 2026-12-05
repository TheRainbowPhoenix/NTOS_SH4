import java.util.*;

public class T08Stress {
    static int order = 0;
    static int a = next("a");
    int inst = next("inst");
    { next("init-block"); }
    static { next("static-block"); }
    static int next(String s) { System.out.println(s + " " + (++order)); return order; }
    T08Stress() { next("ctor"); }

    interface Visitor { void visit(int v); int LIMIT = 3; }
    static class Range implements Iterable {
        final int lo, hi;
        Range(int lo, int hi) { this.lo = lo; this.hi = hi; }
        public Iterator iterator() {
            return new Iterator() {
                int cur = lo;
                public boolean hasNext() { return cur < hi; }
                public Object next() { return new Integer(cur++); }
                public void remove() { throw new UnsupportedOperationException(); }
            };
        }
    }
    static class MyEx extends Exception {
        int code;
        MyEx(String m, int code) { super(m); this.code = code; }
    }
    static void thrower(int n) throws MyEx { if (n > 2) throw new MyEx("too big: " + n, n); }
    class Inner { int v() { return inst * 10; } }
    static class Node<T extends Comparable<T>> {
        T val; Node<T> left, right;
        Node(T v) { val = v; }
        void insert(T v) {
            if (v.compareTo(val) < 0) { if (left == null) left = new Node<T>(v); else left.insert(v); }
            else { if (right == null) right = new Node<T>(v); else right.insert(v); }
        }
        void walk(StringBuffer sb) {
            if (left != null) left.walk(sb);
            sb.append(val).append(' ');
            if (right != null) right.walk(sb);
        }
    }
    static long gcd(long a, long b) { return b == 0 ? a : gcd(b, a % b); }
    static String classify(char c) {
        switch (c) {
            case 'a': case 'e': case 'i': case 'o': case 'u': return "vowel";
            case ' ': return "space";
            default: return Character.isDigit(c) ? "digit" : "other";
        }
    }
    public static void main(String[] args) {
        T08Stress s = new T08Stress();
        T08Stress.Inner in = s.new Inner();
        System.out.println(in.v());
        for (Iterator it = new Range(0, 4).iterator(); it.hasNext();) System.out.print(it.next() + ";");
        System.out.println();
        for (int i = 0; i < 5; i++) {
            try { thrower(i); System.out.println("ok " + i); }
            catch (MyEx e) { System.out.println(e.getMessage() + " code=" + e.code); }
            finally { if (i == 4) System.out.println("done"); }
        }
        Node<String> root = new Node<String>("m");
        String[] words = { "q", "c", "x", "a", "n" };
        for (int i = 0; i < words.length; i++) root.insert(words[i]);
        StringBuffer sb = new StringBuffer();
        root.walk(sb);
        System.out.println(sb);
        int[] arr = { 5, 3, 9, 1 };
        arr[1] += 10; arr[2] <<= 2; arr[3]--; ++arr[0];
        System.out.println(arr[0] + " " + arr[1] + " " + arr[2] + " " + arr[3]);
        System.out.println(gcd(1071L, 462L) + " " + (Long.MAX_VALUE / 3) + " " + (int) 3.99 + " " + (long) -2.5);
        String t = "a1 e";
        for (int i = 0; i < t.length(); i++) System.out.print(classify(t.charAt(i)) + ",");
        System.out.println();
        Hashtable h = new Hashtable();
        for (int i = 0; i < 6; i++) h.put("k" + i, new Integer(i * i));
        System.out.println(h.get("k4") + " " + h.size() + " " + h.containsKey("zz"));
        Object o = new int[] { 1, 2 };
        System.out.println((o instanceof int[]) + " " + (o instanceof Object) + " " + (s instanceof T08Stress));
        final int base = 100;
        Visitor v = new Visitor() { public void visit(int x) { System.out.println("visit " + (base + x) + " " + LIMIT); } };
        v.visit(5);
        double d = 10; d /= 4; float f = 1; f += 0.5f;
        System.out.println(d + " " + f + " " + (1.0 / 0) + " " + (int) Double.NaN);
        String str = null;
        System.out.println("null? " + str + " " + (str == null ? "yes" : "no"));
        StringBuffer big = new StringBuffer();
        for (int i = 0; i < 20; i++) big.append((char) ('a' + i % 26));
        System.out.println(big.reverse());
    }
}
