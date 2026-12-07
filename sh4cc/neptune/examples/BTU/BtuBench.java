/** BtuBench: integer and array work for the SH7305 bytecode unit.  Run it twice and compare:
 *    javab BtuBench          (interpreter, same object model)
 *    javab -btustat BtuBench (the BTU executes the instructions it knows) */
public class BtuBench {
    static int sieve(int n) {
        boolean[] c = new boolean[n + 1];      // byte array: baload/bastore are left to software
        int[] primes = new int[n / 2 + 1];     // word array: native
        int np = 0;
        for (int i = 2; i <= n; i++) {
            if (!c[i]) { primes[np++] = i; for (int j = i * 2; j <= n; j += i) c[j] = true; }
        }
        int sum = 0;
        for (int i = 0; i < np; i++) sum += primes[i];
        return sum;
    }
    static int sieveW(int n) {                 // the same with int[] flags: every array access is native
        int[] c = new int[n + 1];
        int sum = 0;
        for (int i = 2; i <= n; i++) {
            if (c[i] == 0) { sum += i; for (int j = i * 2; j <= n; j += i) c[j] = 1; }
        }
        return sum;
    }
    static int matrix(int n) {
        int[][] a = new int[n][n], b = new int[n][n], c = new int[n][n];
        for (int i = 0; i < n; i++) for (int j = 0; j < n; j++) { a[i][j] = i + j; b[i][j] = i - 2 * j; }
        for (int i = 0; i < n; i++)
            for (int j = 0; j < n; j++) {
                int s = 0;
                for (int k = 0; k < n; k++) s += a[i][k] * b[k][j];
                c[i][j] = s;
            }
        int t = 0;
        for (int i = 0; i < n; i++) t += c[i][i];
        return t;
    }
    static int sort(int n) {
        int[] a = new int[n];
        int x = 12345;
        for (int i = 0; i < n; i++) { x = x * 1103515245 + 12345; a[i] = (x >>> 8) & 0xFFFF; }
        for (int i = 1; i < n; i++) {           // insertion sort
            int v = a[i], j = i - 1;
            while (j >= 0 && a[j] > v) { a[j + 1] = a[j]; j--; }
            a[j + 1] = v;
        }
        for (int i = 1; i < n; i++) if (a[i - 1] > a[i]) return -1;
        return a[0] + a[n / 2] + a[n - 1];
    }
    static long lcg(int n) {
        long x = 1;
        for (int i = 0; i < n; i++) x = x * 6364136223846793005L + 1442695040888963407L;
        return x;
    }
    static int fib(int n) { return n < 2 ? n : fib(n - 1) + fib(n - 2); }
    static int collatz(int limit) {
        int best = 0, bi = 0;
        for (int i = 1; i < limit; i++) {
            int n = i, s = 0;
            while (n != 1) { n = (n & 1) == 0 ? n >> 1 : 3 * n + 1; s++; }
            if (s > best) { best = s; bi = i; }
        }
        return bi * 1000 + best;
    }
    static long t0;
    static void lap(String name, long result) {
        long t = (System.nanoTime() / 1000);
        System.out.println(name + " = " + result + "  (" + (t - t0) + " ms)");
        t0 = (System.nanoTime() / 1000);
    }
    public static void main(String[] args) {
        String only = args.length > 0 ? args[0] : "";
        t0 = System.nanoTime() / 1000;
        if (only.length() == 0 || only.equals("sieve")) lap("sieve(20000)   ", sieve(20000));
        if (only.length() == 0 || only.equals("sieveW")) lap("sieveW(20000)  ", sieveW(20000));
        if (only.length() == 0 || only.equals("matrix")) lap("matrix(24)     ", matrix(24));
        if (only.length() == 0 || only.equals("sort")) lap("sort(600)      ", sort(600));
        if (only.length() == 0 || only.equals("lcg")) lap("lcg(20000)     ", lcg(20000));
        if (only.length() == 0 || only.equals("collatz")) lap("collatz(3000)  ", collatz(3000));
        if (only.length() == 0 || only.equals("fib")) lap("fib(20)        ", fib(20));
    }
}
