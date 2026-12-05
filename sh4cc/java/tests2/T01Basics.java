import java.util.*;

public class T01Basics {
    static int counter;
    static final int K = 3;
    static final String PREFIX = "p" + K;
    int inst = 7;

    interface Op { int apply(int a, int b); }
    static class Add implements Op { public int apply(int a, int b) { return a + b; } }
    static abstract class Animal {
        String name;
        Animal(String n) { name = n; }
        abstract String sound();
        public String toString() { return name + " says " + sound(); }
    }
    static class Dog extends Animal { Dog() { super("dog"); } String sound() { return "woof"; } }
    static class Cat extends Animal { Cat() { super("cat"); } String sound() { return "meow"; } }

    static int fact(int n) { return n <= 1 ? 1 : n * fact(n - 1); }
    static long fib(int n) { long a = 0, b = 1; for (int i = 0; i < n; i++) { long t = a + b; a = b; b = t; } return a; }
    static String describe(int n) {
        switch (n) {
            case 0: return "zero";
            case 1: case 2: case 3: return "small";
            default:
                if (n < 0) return "negative";
                return "big";
        }
    }
    static int sum(int... xs) { int s = 0; for (int x : xs) s += x; return s; }
    static String join(String sep, Object... parts) {
        StringBuffer sb = new StringBuffer();
        for (int i = 0; i < parts.length; i++) { if (i > 0) sb.append(sep); sb.append(parts[i]); }
        return sb.toString();
    }
    static void labeled() {
        outer:
        for (int i = 0; i < 5; i++) {
            for (int j = 0; j < 5; j++) {
                if (j == 3) continue outer;
                if (i == 3) break outer;
                System.out.print(i * 10 + j + " ");
            }
        }
        System.out.println();
    }
    public static void main(String[] args) {
        System.out.println(PREFIX + " " + K);
        System.out.println(fact(10) + " " + fib(50));
        for (int i = -1; i < 6; i++) System.out.print(describe(i) + ",");
        System.out.println();
        System.out.println(sum() + " " + sum(1) + " " + sum(1, 2, 3));
        System.out.println(join("-", 1, "a", 2.5, 'c', true, null));
        labeled();
        Op op = new Add();
        System.out.println(op.apply(3, 4));
        Animal[] zoo = { new Dog(), new Cat() };
        for (Animal a : zoo) System.out.println(a);
        int[][] grid = new int[3][4];
        for (int i = 0; i < 3; i++) for (int j = 0; j < 4; j++) grid[i][j] = i * j;
        int tot = 0;
        for (int[] row : grid) for (int v : row) tot += v;
        System.out.println("grid total " + tot + " " + grid[2].length);
        char c = 'a';
        c += 2;
        c++;
        System.out.println(c + " " + (int) c + " " + (char) (c + 1));
        long big = 1L << 40;
        big >>>= 3;
        System.out.println(big + " " + (big & 0xff) + " " + Long.MAX_VALUE);
        double d = 10 / 4;
        double e = 10 / 4.0;
        System.out.println(d + " " + e + " " + (float) e + " " + (int) 3.99 + " " + (long) -2.5);
        String s = "x";
        s += 1;
        s += 'c';
        s += 2.5;
        s += null;
        System.out.println(s);
        counter += 5;
        counter++;
        --counter;
        counter *= 3;
        System.out.println(counter);
        T01Basics t = new T01Basics();
        t.inst += 3;
        t.inst <<= 2;
        System.out.println(t.inst);
        byte b = (byte) 200;
        short sh = (short) 70000;
        b++;
        sh >>= 1;
        System.out.println(b + " " + sh);
        Integer boxed = 5;
        boxed++;
        int unb = boxed + 1;
        Integer other = unb;
        System.out.println(boxed + " " + unb + " " + (boxed == 6) + " " + other.equals(7));
        boolean flag = args.length == 0 && !(counter > 100) || false;
        System.out.println(flag ? "yes" : "no");
        Object o = flag ? "str" : Integer.valueOf(3);
        System.out.println(o + " " + (o instanceof String) + " " + (o instanceof Integer));
        int x = 5;
        x = x++ + ++x;
        System.out.println(x);
        int[] arr = {5, 3, 9, 1};
        int idx = 0;
        arr[idx++] += 10;
        arr[idx] <<= 1;
        System.out.println(arr[0] + " " + arr[1] + " " + idx);
        System.out.println(1 + 2 + "s" + 1 + 2);
        System.out.println((Object) null + "z");
        final int LOC = 4;
        switch (x) { case LOC + 7: System.out.println("eleven"); break; case 12: System.out.println("twelve"); break; default: System.out.println("other " + x); }
    }
}
