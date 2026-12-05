import java.util.*;

public class T06Misc {
    static int sum(int... xs) { int s = 0; for (int i = 0; i < xs.length; i++) s += xs[i]; return s; }
    static String join(String sep, Object... xs) {
        StringBuffer sb = new StringBuffer();
        for (int i = 0; i < xs.length; i++) { if (i > 0) sb.append(sep); sb.append(xs[i]); }
        return sb.toString();
    }
    interface Shape { double area(); }
    static class Sq implements Shape { int s; Sq(int s) { this.s = s; } public double area() { return s * s; } }
    static class Circ implements Shape { int r; Circ(int r) { this.r = r; } public double area() { return 3 * r * r; } }
    static int fib(int n) { return n < 2 ? n : fib(n - 1) + fib(n - 2); }
    public static void main(String[] args) {
        System.out.println(sum() + " " + sum(1) + " " + sum(1, 2, 3));
        System.out.println(join(",", "a", 1, 2L, 'c', true));
        Shape[] ss = { new Sq(3), new Circ(2) };
        double t = 0;
        for (Shape s : ss) t += s.area();
        System.out.println(t);
        outer:
        for (int i = 0; i < 5; i++) {
            for (int j = 0; j < 5; j++) {
                if (j == 3) continue outer;
                if (i == 3) break outer;
                System.out.print(i * 10 + j + " ");
            }
        }
        System.out.println();
        Integer a = 127, b = 127;
        System.out.println(a.equals(b) + " " + (a + b));
        long l = 1L << 40; int sh = (int) (l >>> 38);
        System.out.println(l + " " + sh + " " + (-17 >> 2) + " " + (-17 >>> 28) + " " + (-17 % 5));
        char c = 'a'; c += 2; c++;
        System.out.println(c + " " + (int) c + " " + (char) (c + 1));
        byte by = (byte) 200; short sh2 = (short) 70000;
        System.out.println(by + " " + sh2);
        String s = "hello";
        switch (s) { case "hi": System.out.println("hi"); break; case "hello": System.out.println("HELLO"); default: System.out.println("fall"); }
        System.out.println(fib(20));
        Vector v = new Vector();
        for (int i = 0; i < 5; i++) v.add(new Integer(i * i));
        System.out.println(v);
        StringBuffer sb = new StringBuffer();
        int k = 0;
        do { sb.append(k); k += 2; } while (k < 10);
        System.out.println(sb);
        int[][] grid = new int[3][4];
        for (int i = 0; i < 3; i++) for (int j = 0; j < 4; j++) grid[i][j] = i * j;
        System.out.println(grid[2][3] + " " + grid.length + " " + grid[0].length);
        try { Object o = "x"; Integer bad = (Integer) o; }
        catch (ClassCastException e) { System.out.println("CCE"); }
        try { int[] z = new int[2]; z[2] = 1; }
        catch (ArrayIndexOutOfBoundsException e) { System.out.println("AIOOBE"); }
        finally { System.out.println("fin"); }
        System.out.println(1.5f * 2 + " " + 10 / 4 + " " + 10 / 4.0 + " " + (5 & 3 | 8 ^ 2));
    }
}
