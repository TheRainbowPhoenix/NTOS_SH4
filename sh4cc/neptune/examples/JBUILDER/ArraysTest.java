import java.util.Arrays;
public class ArraysTest {
    public static void main(String[] args) {
        int[] a = new int[20];
        for (int i = 0; i < a.length; i++) a[i] = (i * 7919) % 31 - 15;
        System.out.println(Arrays.toString(a));
        Arrays.sort(a);
        System.out.println(Arrays.toString(a));
        byte[] b = new byte[10];
        for (int i = 0; i < 10; i++) b[i] = (byte) (i * 50);
        System.out.println(Arrays.toString(b));
        char[] c = "hello world".toCharArray();
        Arrays.sort(c);
        System.out.println(new String(c) + "|" + String.valueOf(c, 0, 3));
        short[] s = {1000, -1000, 32767, (short) 40000};
        long[] l = {1L << 40, -5L, 0};
        double[] d = {1.5, -0.25, 1e100};
        boolean[] z = new boolean[3];
        z[1] = true;
        System.out.println(Arrays.toString(s) + Arrays.toString(l) + Arrays.toString(d) + Arrays.toString(z));
        int[][] m = new int[4][5];
        for (int i = 0; i < 4; i++) for (int j = 0; j < 5; j++) m[i][j] = i * j;
        int tr = 0;
        for (int[] row : m) for (int v : row) tr += v;
        System.out.println("matrix sum " + tr + " " + m.length + "x" + m[0].length);
        int[][] jag = new int[3][];
        for (int i = 0; i < 3; i++) { jag[i] = new int[i + 1]; Arrays.fill(jag[i], i); }
        System.out.println(Arrays.toString(jag[2]) + jag[1].length);
        long[][][] cube = new long[2][3][4];
        cube[1][2][3] = 99;
        System.out.println(cube[1][2][3] + cube[0][0][0]);
        int[] src = {1, 2, 3, 4, 5, 6, 7, 8};
        System.arraycopy(src, 0, src, 2, 5);
        System.out.println(Arrays.toString(src));
        int[] cp = src.clone();
        cp[0] = 100;
        System.out.println(src[0] + " " + cp[0] + " " + Arrays.equals(src, cp));
        int[] big = Arrays.copyOf(src, 12);
        System.out.println(Arrays.toString(big) + Arrays.toString(Arrays.copyOfRange(src, 2, 5)));
        String[] words = {"pear", "apple", "fig", "banana"};
        Arrays.sort(words);
        System.out.println(Arrays.toString(words));
        int[] primes = new int[1000];
        boolean[] comp = new boolean[8000];
        int np = 0;
        for (int i = 2; i < 8000 && np < 1000; i++) {
            if (!comp[i]) { primes[np++] = i; for (int j = i * i; j < 8000; j += i) comp[j] = true; }
        }
        System.out.println(np + " primes, last " + primes[np - 1]);
        Object[] objs = new String[2];
        try { objs[0] = Integer.valueOf(1); } catch (ArrayStoreException e) { System.out.println("ASE"); }
        char[][] grid = new char[3][3];
        for (char[] row : grid) Arrays.fill(row, '.');
        grid[1][1] = '#';
        for (char[] row : grid) System.out.println(new String(row));
    }
}
