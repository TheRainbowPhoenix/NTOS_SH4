public class Bench {
    static int fib(int n) { return n < 2 ? n : fib(n - 1) + fib(n - 2); }
    static int sieve(int n) {
        boolean[] c = new boolean[n + 1];
        int cnt = 0;
        for (int i = 2; i <= n; i++) {
            if (!c[i]) { cnt++; for (int j = i + i; j <= n; j += i) c[j] = true; }
        }
        return cnt;
    }
    static int loop(int n) {
        int a = 0, b = 1;
        for (int i = 0; i < n; i++) { int t = a + b * 3; a = b ^ (t >> 2); b = t - i; }
        return a + b;
    }
    static void bubble(int[] a) {
        for (int i = 0; i < a.length; i++)
            for (int j = 0; j + 1 < a.length - i; j++)
                if (a[j] > a[j + 1]) { int t = a[j]; a[j] = a[j + 1]; a[j + 1] = t; }
    }
    static long matmul(int n) {
        int[][] x = new int[n][n], y = new int[n][n], z = new int[n][n];
        for (int i = 0; i < n; i++) for (int j = 0; j < n; j++) { x[i][j] = i + j; y[i][j] = i - j; }
        for (int i = 0; i < n; i++) for (int j = 0; j < n; j++) { int s = 0; for (int k = 0; k < n; k++) s += x[i][k] * y[k][j]; z[i][j] = s; }
        long t = 0;
        for (int i = 0; i < n; i++) for (int j = 0; j < n; j++) t += z[i][j];
        return t;
    }
    static String strings(int n) {
        StringBuilder sb = new StringBuilder();
        for (int i = 0; i < n; i++) { sb.append(Integer.toString(i % 97)); if (sb.length() > 200) sb.setLength(10); }
        return sb.toString();
    }
    static long time(String what, long t0) {
        long t = System.currentTimeMillis();
        System.err.println(what + ": " + (t - t0) + " ms");
        return t;
    }
    public static void main(String[] args) {
        long t = System.currentTimeMillis();
        System.out.println("fib(24) = " + fib(24)); t = time("fib", t);
        System.out.println("sieve(200000) = " + sieve(200000)); t = time("sieve", t);
        System.out.println("loop = " + loop(3000000)); t = time("loop", t);
        int[] arr = new int[600];
        for (int i = 0; i < arr.length; i++) arr[i] = (i * 7919) % 1000;
        bubble(arr);
        System.out.println("bubble " + arr[0] + " " + arr[299] + " " + arr[599]); t = time("bubble", t);
        System.out.println("matmul " + matmul(60)); t = time("matmul", t);
        System.out.println("strings " + strings(20000)); t = time("strings", t);
    }
}
