public class Micro {
    int f;
    static int g;
    static int id(int x) { return x; }
    int vid(int x) { return x + f; }
    public static void main(String[] args) {
        int n = 20000;
        Micro m = new Micro();
        long t = System.currentTimeMillis();
        int s = 0;
        for (int i = 0; i < n; i++) s += i;
        long t1 = System.currentTimeMillis(); System.out.println("empty loop " + s); System.err.println("empty " + (t1 - t)); t = t1;
        for (int i = 0; i < n; i++) s += id(i);
        t1 = System.currentTimeMillis(); System.out.println("static call " + s); System.err.println("static call " + (t1 - t)); t = t1;
        for (int i = 0; i < n; i++) s += m.vid(i);
        t1 = System.currentTimeMillis(); System.out.println("virtual call " + s); System.err.println("virtual call " + (t1 - t)); t = t1;
        for (int i = 0; i < n; i++) { m.f = i; s += m.f; }
        t1 = System.currentTimeMillis(); System.out.println("field " + s); System.err.println("field " + (t1 - t)); t = t1;
        for (int i = 0; i < n; i++) { g = i; s += g; }
        t1 = System.currentTimeMillis(); System.out.println("static field " + s); System.err.println("static field " + (t1 - t)); t = t1;
        int[] a = new int[16];
        for (int i = 0; i < n; i++) { a[i & 15] = i; s += a[(i + 3) & 15]; }
        t1 = System.currentTimeMillis(); System.out.println("array " + s); System.err.println("array " + (t1 - t)); t = t1;
        for (int i = 0; i < n / 10; i++) { Object o = new Object(); s += o == null ? 1 : 0; }
        t1 = System.currentTimeMillis(); System.out.println("new " + s); System.err.println("new/10 " + (t1 - t)); t = t1;
    }
}
