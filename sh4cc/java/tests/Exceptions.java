class MyException extends Exception {
    final int code;
    MyException(String msg, int code) { super(msg); this.code = code; }
}
class Res implements AutoCloseable {
    final String n;
    Res(String n) { this.n = n; System.out.println("open " + n); }
    public void close() { System.out.println("close " + n); }
}
public class Exceptions {
    static int depth(int n) throws MyException {
        if (n == 0) throw new MyException("bottom", 42);
        try { return depth(n - 1) + 1; } finally { if (n == 3) System.out.println("finally at 3"); }
    }
    static int tryFinally() {
        int x = 1;
        try { return x; } finally { x = 2; System.out.println("finally runs"); }
    }
    static void npe(int[] a) { a[0] = 1; }
    static String nested(int k) {
        try {
            try {
                if (k == 0) throw new IllegalStateException("inner");
                if (k == 1) return "no throw";
                Object o = "x"; Integer i = (Integer) o; return "unreachable" + i;
            } catch (IllegalStateException e) {
                throw new RuntimeException("wrapped", e);
            }
        } catch (RuntimeException e) {
            return "outer caught " + (e instanceof ClassCastException ? "CCE" : e.getMessage()) + " / " + (e.getCause() == null ? "-" : e.getCause().getMessage()) + " / " + e.getClass().getName();
        }
    }
    public static void main(String[] args) {
        try { depth(5); } catch (MyException e) { System.out.println("caught " + e.getMessage() + " code " + e.code); }
        System.out.println(tryFinally());
        try { npe(null); } catch (NullPointerException e) { System.out.println("NPE caught"); }
        int[] arr = new int[3];
        try { arr[3] = 1; } catch (ArrayIndexOutOfBoundsException e) { System.out.println("AIOOBE " + e.getMessage()); }
        try { arr[-1] = 1; } catch (ArrayIndexOutOfBoundsException e) { System.out.println("AIOOBE " + e.getMessage()); }
        try { System.out.println(arr[10]); } catch (RuntimeException e) { System.out.println("as RuntimeException: " + e); }
        try { int z = 0; System.out.println(10 / z); } catch (ArithmeticException e) { System.out.println(e); }
        try { long z = 0; System.out.println(10L % z); } catch (ArithmeticException e) { System.out.println("long " + e.getMessage()); }
        try { Object s = "s"; Integer i = (Integer) s; } catch (ClassCastException e) { System.out.println("CCE"); }
        try { int[] neg = new int[-5]; } catch (NegativeArraySizeException e) { System.out.println("NASE " + e.getMessage()); }
        try { String s = null; s.length(); } catch (NullPointerException e) { System.out.println("NPE on call"); }
        try { Integer.parseInt("12x"); } catch (NumberFormatException e) { System.out.println(e.getMessage()); }
        for (int k = 0; k < 3; k++) System.out.println(nested(k));
        try (Res a = new Res("A"); Res b = new Res("B")) { System.out.println("body"); throw new IllegalArgumentException("in body"); }
        catch (IllegalArgumentException e) { System.out.println("after close: " + e.getMessage()); }
        int[] data = {5, 0, 2};
        int ok = 0, bad = 0;
        for (int i = 0; i < 1000; i++) {
            try { ok += 100 / data[i % 4]; } catch (ArithmeticException e) { bad++; } catch (ArrayIndexOutOfBoundsException e) { bad += 1000; }
        }
        System.out.println(ok + " " + bad);
        try { throw new Error("custom error"); } catch (Throwable t) { System.out.println("Throwable: " + t); }
        try { recurse(0); } catch (StackOverflowError e) { System.out.println("StackOverflowError caught"); }
        System.out.println("done");
    }
    static int recurse(int n) { return recurse(n + 1) + 1; }
}
