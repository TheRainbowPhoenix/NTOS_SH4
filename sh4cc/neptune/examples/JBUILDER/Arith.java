public class Arith {
    static int sdiv(int a, int b) { return a / b; }
    public static void main(String[] args) {
        int[] iv = {0, 1, -1, 7, -7, 100, Integer.MAX_VALUE, Integer.MIN_VALUE, 12345678, -98765};
        int acc = 0;
        for (int x : iv) {
            for (int y : iv) {
                acc = acc * 31 + (x + y);
                acc = acc * 31 + (x - y);
                acc = acc * 31 + (x * y);
                if (y != 0) { acc = acc * 31 + (x / y); acc = acc * 31 + (x % y); }
                acc ^= (x << (y & 31)) ^ (x >> (y & 31)) ^ (x >>> (y & 31));
                acc += (x & y) | (x ^ ~y);
                acc += (x < y ? 1 : 0) + (x <= y ? 2 : 0) + (x == y ? 4 : 0) + (x != y ? 8 : 0) + (x > y ? 16 : 0) + (x >= y ? 32 : 0);
            }
            acc += (byte) x + (short) x + (char) x;
            acc += -x;
        }
        System.out.println("int acc " + acc);
        long[] lv = {0L, 1L, -1L, 3000000000L, -3000000000L, Long.MAX_VALUE, Long.MIN_VALUE, 0x123456789ABCDEFL};
        long lacc = 0;
        for (long x : lv) {
            for (long y : lv) {
                lacc = lacc * 31 + (x + y);
                lacc = lacc * 31 + (x - y);
                lacc = lacc * 31 + (x * y);
                if (y != 0) { lacc = lacc * 31 + (x / y); lacc = lacc * 31 + (x % y); }
                lacc ^= (x << (int) (y & 63)) ^ (x >> (int) (y & 63)) ^ (x >>> (int) (y & 63));
                lacc += (x & y) | (x ^ ~y);
                lacc += x < y ? 1 : (x == y ? 2 : 3);
            }
            lacc += (int) x;
            lacc += -x;
        }
        System.out.println("long acc " + lacc);
        double[] dv = {0.0, 1.0, -1.5, 3.25, 1e10, -2.5e-3, Math.PI};
        double dacc = 0;
        for (double x : dv) {
            for (double y : dv) {
                dacc += x + y;
                dacc += x - y;
                dacc += x * y;
                if (y != 0) dacc += x / y;
                if (x < y) dacc += 1;
            }
        }
        System.out.println("double acc " + dacc);
        float f = 0.1f;
        float facc = 0;
        for (int i = 0; i < 100; i++) facc += f * i;
        System.out.println("float acc " + facc);
        System.out.println((int) 3.99 + " " + (int) -3.99 + " " + (long) 1e19 + " " + (int) Double.NaN + " " + (int) 1e10f);
        System.out.println((double) 7 / 2 + " " + 7 / 2 + " " + (float) 1 / 3 + " " + 1.0 / 0 + " " + -1.0 / 0 + " " + 0.0 / 0);
        System.out.println(Math.sqrt(2) + " " + Math.pow(2, 0.5) + " " + Math.abs(-5) + " " + Math.max(3, 9) + " " + Math.min(-2L, 4L));
        System.out.println(Math.sin(1.0) + " " + Math.cos(1.0) + " " + Math.floor(-2.5) + " " + Math.ceil(-2.5) + " " + Math.round(2.5) + " " + Math.round(-2.5));
        System.out.println(5 % 3 + " " + -5 % 3 + " " + 5 % -3 + " " + 5.5 % 2 + " " + Integer.MIN_VALUE / -1);
        char c = 'A';
        c += 2;
        System.out.println(c + " " + (int) c + " " + (char) (c + 1) + " " + Character.isDigit('7') + " " + Character.toUpperCase('q'));
        int k = 0;
        k += 1000; k -= 3; k *= 7; k /= 2; k %= 1000; k <<= 3; k >>= 1; k >>>= 1; k |= 0x100; k &= 0xFFF; k ^= 0xAA;
        System.out.println("k " + k);
        try { sdiv(1, 0); } catch (ArithmeticException e) { System.out.println("caught " + e.getMessage()); }
        System.out.println(Integer.toHexString(-1) + " " + Integer.toBinaryString(10) + " " + Long.toHexString(255L) + " " + Integer.parseInt("-1234") + " " + Integer.toString(255, 16));
        System.out.println(0.1 + 0.2);
        System.out.println(100.0 / 3);
        System.out.println(1e-5 + " " + 123456789.0 + " " + 1e21 + " " + 0.5f + " " + 3.0e-10f);
    }
}
