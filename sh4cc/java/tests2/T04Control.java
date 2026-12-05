public class T04Control {
    static class MyEx extends Exception { int code; MyEx(String m, int c) { super(m); code = c; } }
    static int f(int n) throws MyEx {
        try {
            if (n == 0) throw new MyEx("zero", 1);
            return 10 / n;
        } catch (ArithmeticException e) {
            return -1;
        } finally {
            System.out.print("[fin" + n + "]");
        }
    }
    static int g() {
        int x = 0;
        for (int i = 0; i < 10; i++) {
            try {
                if (i % 2 == 0) continue;
                if (i == 7) break;
                x += i;
            } finally {
                x += 100;
            }
        }
        return x;
    }
    static String h(String s) {
        switch (s) {
            case "a": case "b": return "ab";
            case "hello": return "greeting";
            default: return "other";
        }
    }
    static int nested() {
        try {
            try { throw new IllegalStateException("inner"); }
            finally { System.out.print("<f1>"); }
        } catch (RuntimeException e) {
            System.out.print("<c:" + e.getMessage() + ">");
            return 5;
        } finally {
            System.out.print("<f2>");
        }
    }
    static int whileLoops() {
        int i = 0, s = 0;
        while (true) { if (++i > 10) break; if (i % 3 == 0) continue; s += i; }
        do { s += 1; } while (s < 50);
        for (;;) { s++; if (s > 60) return s; }
    }
    static synchronized int sync(Object lock) {
        synchronized (lock) { return 3; }
    }
    public static void main(String[] args) {
        try {
            System.out.println(f(5));
            System.out.println(f(0));
        } catch (MyEx e) {
            System.out.println("caught " + e.getMessage() + " " + e.code);
        }
        System.out.println(g());
        System.out.println(h("a") + h("hello") + h("zzz"));
        System.out.println(nested());
        System.out.println(whileLoops());
        System.out.println(sync("x"));
        try {
            Object o = "s";
            Integer i = (Integer) o;
        } catch (ClassCastException e) { System.out.println("cce"); }
        try {
            int[] a = new int[2];
            a[2] = 1;
        } catch (ArrayIndexOutOfBoundsException e) { System.out.println("aioobe " + e.getMessage()); }
        try { Object o = null; o.toString(); } catch (NullPointerException e) { System.out.println("npe"); }
        try { throw new Error("custom"); } catch (Throwable t) { System.out.println(t); }
        int k = 0;
        try { k = 1; throw new RuntimeException("x"); } catch (RuntimeException | Error e) { k = 2; } finally { k += 10; }
        System.out.println(k);
    }
}
