package java.util;
public class Arrays {
    private Arrays() { }
    private static void rng(int len, int a, int b) {
        if (a > b) throw new IllegalArgumentException("fromIndex(" + a + ") > toIndex(" + b + ")");
        if (a < 0) throw new ArrayIndexOutOfBoundsException("Array index out of range: " + a);
        if (b > len) throw new ArrayIndexOutOfBoundsException("Array index out of range: " + b);
    }
    public static String toString(int[] a) { if (a == null) return "null"; StringBuffer s = new StringBuffer("["); for (int i = 0; i < a.length; i++) { if (i > 0) s.append(", "); s.append(a[i]); } return s.append(']').toString(); }
    public static String toString(long[] a) { if (a == null) return "null"; StringBuffer s = new StringBuffer("["); for (int i = 0; i < a.length; i++) { if (i > 0) s.append(", "); s.append(a[i]); } return s.append(']').toString(); }
    public static String toString(short[] a) { if (a == null) return "null"; StringBuffer s = new StringBuffer("["); for (int i = 0; i < a.length; i++) { if (i > 0) s.append(", "); s.append(a[i]); } return s.append(']').toString(); }
    public static String toString(byte[] a) { if (a == null) return "null"; StringBuffer s = new StringBuffer("["); for (int i = 0; i < a.length; i++) { if (i > 0) s.append(", "); s.append(a[i]); } return s.append(']').toString(); }
    public static String toString(char[] a) { if (a == null) return "null"; StringBuffer s = new StringBuffer("["); for (int i = 0; i < a.length; i++) { if (i > 0) s.append(", "); s.append(a[i]); } return s.append(']').toString(); }
    public static String toString(boolean[] a) { if (a == null) return "null"; StringBuffer s = new StringBuffer("["); for (int i = 0; i < a.length; i++) { if (i > 0) s.append(", "); s.append(a[i]); } return s.append(']').toString(); }
    public static String toString(float[] a) { if (a == null) return "null"; StringBuffer s = new StringBuffer("["); for (int i = 0; i < a.length; i++) { if (i > 0) s.append(", "); s.append(a[i]); } return s.append(']').toString(); }
    public static String toString(double[] a) { if (a == null) return "null"; StringBuffer s = new StringBuffer("["); for (int i = 0; i < a.length; i++) { if (i > 0) s.append(", "); s.append(a[i]); } return s.append(']').toString(); }
    public static String toString(Object[] a) { if (a == null) return "null"; StringBuffer s = new StringBuffer("["); for (int i = 0; i < a.length; i++) { if (i > 0) s.append(", "); s.append(String.valueOf(a[i])); } return s.append(']').toString(); }
    public static void fill(int[] a, int v) { for (int i = 0; i < a.length; i++) a[i] = v; }
    public static void fill(long[] a, long v) { for (int i = 0; i < a.length; i++) a[i] = v; }
    public static void fill(byte[] a, byte v) { for (int i = 0; i < a.length; i++) a[i] = v; }
    public static void fill(char[] a, char v) { for (int i = 0; i < a.length; i++) a[i] = v; }
    public static void fill(boolean[] a, boolean v) { for (int i = 0; i < a.length; i++) a[i] = v; }
    public static void fill(double[] a, double v) { for (int i = 0; i < a.length; i++) a[i] = v; }
    public static void fill(Object[] a, Object v) { for (int i = 0; i < a.length; i++) a[i] = v; }
    public static void fill(int[] a, int f, int t, int v) { rng(a.length, f, t); for (int i = f; i < t; i++) a[i] = v; }
    public static void sort(int[] a) { sort(a, 0, a.length); }
    public static void sort(int[] a, int f, int t) {
        rng(a.length, f, t);
        for (int i = f + 1; i < t; i++) { int v = a[i], j = i - 1; while (j >= f && a[j] > v) { a[j + 1] = a[j]; j--; } a[j + 1] = v; if (i > f + 40) { qs(a, f, t - 1); return; } }
    }
    private static void qs(int[] a, int lo, int hi) {
        while (lo < hi) {
            int p = a[(lo + hi) >>> 1], i = lo, j = hi;
            while (i <= j) { while (a[i] < p) i++; while (a[j] > p) j--; if (i <= j) { int t = a[i]; a[i] = a[j]; a[j] = t; i++; j--; } }
            if (j - lo < hi - i) { qs(a, lo, j); lo = i; } else { qs(a, i, hi); hi = j; }
        }
    }
    public static void sort(long[] a) { for (int i = 1; i < a.length; i++) { long v = a[i]; int j = i - 1; while (j >= 0 && a[j] > v) { a[j + 1] = a[j]; j--; } a[j + 1] = v; } }
    public static void sort(char[] a) { for (int i = 1; i < a.length; i++) { char v = a[i]; int j = i - 1; while (j >= 0 && a[j] > v) { a[j + 1] = a[j]; j--; } a[j + 1] = v; } }
    public static void sort(byte[] a) { for (int i = 1; i < a.length; i++) { byte v = a[i]; int j = i - 1; while (j >= 0 && a[j] > v) { a[j + 1] = a[j]; j--; } a[j + 1] = v; } }
    public static void sort(double[] a) { for (int i = 1; i < a.length; i++) { double v = a[i]; int j = i - 1; while (j >= 0 && a[j] > v) { a[j + 1] = a[j]; j--; } a[j + 1] = v; } }
    public static void sort(Object[] a) { sort(a, null); }
    public static void sort(Object[] a, Comparator c) {          /* stable merge sort */
        Object[] t = new Object[a.length]; ms(a, t, 0, a.length, c);
    }
    private static int cmp(Object x, Object y, Comparator c) { return c != null ? c.compare(x, y) : ((Comparable) x).compareTo(y); }
    private static void ms(Object[] a, Object[] t, int lo, int hi, Comparator c) {
        if (hi - lo < 2) return;
        int mid = (lo + hi) >>> 1; ms(a, t, lo, mid, c); ms(a, t, mid, hi, c);
        int i = lo, j = mid, k = lo;
        while (i < mid && j < hi) t[k++] = cmp(a[j], a[i], c) < 0 ? a[j++] : a[i++];
        while (i < mid) t[k++] = a[i++];
        while (j < hi) t[k++] = a[j++];
        System.arraycopy(t, lo, a, lo, hi - lo);
    }
    public static boolean equals(int[] a, int[] b) { if (a == b) return true; if (a == null || b == null || a.length != b.length) return false; for (int i = 0; i < a.length; i++) if (a[i] != b[i]) return false; return true; }
    public static boolean equals(Object[] a, Object[] b) { if (a == b) return true; if (a == null || b == null || a.length != b.length) return false; for (int i = 0; i < a.length; i++) if (a[i] == null ? b[i] != null : !a[i].equals(b[i])) return false; return true; }
    public static int[] copyOf(int[] a, int n) { if (n < 0) throw new NegativeArraySizeException(String.valueOf(n)); int[] r = new int[n]; System.arraycopy(a, 0, r, 0, n < a.length ? n : a.length); return r; }
    public static long[] copyOf(long[] a, int n) { long[] r = new long[n]; System.arraycopy(a, 0, r, 0, n < a.length ? n : a.length); return r; }
    public static char[] copyOf(char[] a, int n) { char[] r = new char[n]; System.arraycopy(a, 0, r, 0, n < a.length ? n : a.length); return r; }
    public static byte[] copyOf(byte[] a, int n) { byte[] r = new byte[n]; System.arraycopy(a, 0, r, 0, n < a.length ? n : a.length); return r; }
    public static Object[] copyOf(Object[] a, int n) { Object[] r = new Object[n]; System.arraycopy(a, 0, r, 0, n < a.length ? n : a.length); return r; }
    public static int[] copyOfRange(int[] a, int f, int t) {
        if (f > t) throw new IllegalArgumentException(f + " > " + t);
        if (f < 0 || f > a.length) throw new ArrayIndexOutOfBoundsException("Array index out of range: " + f);
        int[] r = new int[t - f]; int n = a.length - f; if (n > t - f) n = t - f; System.arraycopy(a, f, r, 0, n); return r;
    }
    public static byte[] copyOfRange(byte[] a, int f, int t) { byte[] r = new byte[t - f]; int n = a.length - f; if (n > t - f) n = t - f; System.arraycopy(a, f, r, 0, n); return r; }
    public static int binarySearch(int[] a, int k) { int lo = 0, hi = a.length - 1; while (lo <= hi) { int m = (lo + hi) >>> 1; if (a[m] < k) lo = m + 1; else if (a[m] > k) hi = m - 1; else return m; } return -(lo + 1); }
    public static int hashCode(int[] a) { if (a == null) return 0; int h = 1; for (int i = 0; i < a.length; i++) h = 31 * h + a[i]; return h; }
    public static <T> List<T> asList(T... a) {
        final T[] arr = a;
        return new AbstractList<T>() {
            public int size() { return arr.length; }
            public T get(int i) { return arr[i]; }
            public T set(int i, T v) { T o = arr[i]; arr[i] = v; return o; }
            public Object[] toArray() { Object[] r = new Object[arr.length]; System.arraycopy(arr, 0, r, 0, arr.length); return r; }
        };
    }
    public static void sort(Object[] a, int f, int t) { sort(a, f, t, null); }
    public static void sort(Object[] a, int f, int t, Comparator c) { rng(a.length, f, t); Object[] x = new Object[t - f]; System.arraycopy(a, f, x, 0, t - f); sort(x, c); System.arraycopy(x, 0, a, f, t - f); }
    public static void sort(long[] a, int f, int t) { rng(a.length, f, t); for (int i = f + 1; i < t; i++) { long v = a[i]; int j = i - 1; while (j >= f && a[j] > v) { a[j + 1] = a[j]; j--; } a[j + 1] = v; } }
    public static void sort(char[] a, int f, int t) { rng(a.length, f, t); for (int i = f + 1; i < t; i++) { char v = a[i]; int j = i - 1; while (j >= f && a[j] > v) { a[j + 1] = a[j]; j--; } a[j + 1] = v; } }
    public static void sort(byte[] a, int f, int t) { rng(a.length, f, t); for (int i = f + 1; i < t; i++) { byte v = a[i]; int j = i - 1; while (j >= f && a[j] > v) { a[j + 1] = a[j]; j--; } a[j + 1] = v; } }
    public static void sort(double[] a, int f, int t) { rng(a.length, f, t); for (int i = f + 1; i < t; i++) { double v = a[i]; int j = i - 1; while (j >= f && a[j] > v) { a[j + 1] = a[j]; j--; } a[j + 1] = v; } }
    public static void sort(short[] a) { for (int i = 1; i < a.length; i++) { short v = a[i]; int j = i - 1; while (j >= 0 && a[j] > v) { a[j + 1] = a[j]; j--; } a[j + 1] = v; } }
    public static void sort(float[] a) { for (int i = 1; i < a.length; i++) { float v = a[i]; int j = i - 1; while (j >= 0 && a[j] > v) { a[j + 1] = a[j]; j--; } a[j + 1] = v; } }
    public static void fill(short[] a, short v) { for (int i = 0; i < a.length; i++) a[i] = v; }
    public static void fill(float[] a, float v) { for (int i = 0; i < a.length; i++) a[i] = v; }
    public static void fill(long[] a, int f, int t, long v) { rng(a.length, f, t); for (int i = f; i < t; i++) a[i] = v; }
    public static void fill(char[] a, int f, int t, char v) { rng(a.length, f, t); for (int i = f; i < t; i++) a[i] = v; }
    public static void fill(byte[] a, int f, int t, byte v) { rng(a.length, f, t); for (int i = f; i < t; i++) a[i] = v; }
    public static void fill(double[] a, int f, int t, double v) { rng(a.length, f, t); for (int i = f; i < t; i++) a[i] = v; }
    public static void fill(boolean[] a, int f, int t, boolean v) { rng(a.length, f, t); for (int i = f; i < t; i++) a[i] = v; }
    public static void fill(Object[] a, int f, int t, Object v) { rng(a.length, f, t); for (int i = f; i < t; i++) a[i] = v; }
    public static short[] copyOf(short[] a, int n) { short[] r = new short[n]; System.arraycopy(a, 0, r, 0, n < a.length ? n : a.length); return r; }
    public static float[] copyOf(float[] a, int n) { float[] r = new float[n]; System.arraycopy(a, 0, r, 0, n < a.length ? n : a.length); return r; }
    public static double[] copyOf(double[] a, int n) { double[] r = new double[n]; System.arraycopy(a, 0, r, 0, n < a.length ? n : a.length); return r; }
    public static boolean[] copyOf(boolean[] a, int n) { boolean[] r = new boolean[n]; System.arraycopy(a, 0, r, 0, n < a.length ? n : a.length); return r; }
    public static long[] copyOfRange(long[] a, int f, int t) { long[] r = new long[t - f]; int n = a.length - f; if (n > t - f) n = t - f; System.arraycopy(a, f, r, 0, n); return r; }
    public static char[] copyOfRange(char[] a, int f, int t) { char[] r = new char[t - f]; int n = a.length - f; if (n > t - f) n = t - f; System.arraycopy(a, f, r, 0, n); return r; }
    public static double[] copyOfRange(double[] a, int f, int t) { double[] r = new double[t - f]; int n = a.length - f; if (n > t - f) n = t - f; System.arraycopy(a, f, r, 0, n); return r; }
    public static Object[] copyOfRange(Object[] a, int f, int t) { Object[] r = new Object[t - f]; int n = a.length - f; if (n > t - f) n = t - f; System.arraycopy(a, f, r, 0, n); return r; }
    public static boolean equals(long[] a, long[] b) { if (a == b) return true; if (a == null || b == null || a.length != b.length) return false; for (int i = 0; i < a.length; i++) if (a[i] != b[i]) return false; return true; }
    public static boolean equals(char[] a, char[] b) { if (a == b) return true; if (a == null || b == null || a.length != b.length) return false; for (int i = 0; i < a.length; i++) if (a[i] != b[i]) return false; return true; }
    public static boolean equals(byte[] a, byte[] b) { if (a == b) return true; if (a == null || b == null || a.length != b.length) return false; for (int i = 0; i < a.length; i++) if (a[i] != b[i]) return false; return true; }
    public static boolean equals(double[] a, double[] b) { if (a == b) return true; if (a == null || b == null || a.length != b.length) return false; for (int i = 0; i < a.length; i++) if (Double.doubleToLongBits(a[i]) != Double.doubleToLongBits(b[i])) return false; return true; }
    public static boolean equals(boolean[] a, boolean[] b) { if (a == b) return true; if (a == null || b == null || a.length != b.length) return false; for (int i = 0; i < a.length; i++) if (a[i] != b[i]) return false; return true; }
    public static int binarySearch(long[] a, long k) { int lo = 0, hi = a.length - 1; while (lo <= hi) { int m = (lo + hi) >>> 1; if (a[m] < k) lo = m + 1; else if (a[m] > k) hi = m - 1; else return m; } return -(lo + 1); }
    public static int binarySearch(char[] a, char k) { int lo = 0, hi = a.length - 1; while (lo <= hi) { int m = (lo + hi) >>> 1; if (a[m] < k) lo = m + 1; else if (a[m] > k) hi = m - 1; else return m; } return -(lo + 1); }
    public static int binarySearch(double[] a, double k) { int lo = 0, hi = a.length - 1; while (lo <= hi) { int m = (lo + hi) >>> 1; if (a[m] < k) lo = m + 1; else if (a[m] > k) hi = m - 1; else return m; } return -(lo + 1); }
    public static int binarySearch(Object[] a, Object k) { return binarySearch(a, k, null); }
    public static int binarySearch(Object[] a, Object k, Comparator c) { int lo = 0, hi = a.length - 1; while (lo <= hi) { int m = (lo + hi) >>> 1; int r = cmp(a[m], k, c); if (r < 0) lo = m + 1; else if (r > 0) hi = m - 1; else return m; } return -(lo + 1); }
    public static int hashCode(long[] a) { if (a == null) return 0; int h = 1; for (int i = 0; i < a.length; i++) h = 31 * h + (int) (a[i] ^ (a[i] >>> 32)); return h; }
    public static int hashCode(char[] a) { if (a == null) return 0; int h = 1; for (int i = 0; i < a.length; i++) h = 31 * h + a[i]; return h; }
    public static int hashCode(byte[] a) { if (a == null) return 0; int h = 1; for (int i = 0; i < a.length; i++) h = 31 * h + a[i]; return h; }
    public static int hashCode(Object[] a) { if (a == null) return 0; int h = 1; for (int i = 0; i < a.length; i++) h = 31 * h + (a[i] == null ? 0 : a[i].hashCode()); return h; }
    public static String deepToString(Object[] a) {
        if (a == null) return "null";
        StringBuffer s = new StringBuffer("[");
        for (int i = 0; i < a.length; i++) {
            if (i > 0) s.append(", ");
            Object o = a[i];
            if (o instanceof Object[]) s.append(deepToString((Object[]) o));
            else if (o instanceof int[]) s.append(toString((int[]) o)); else if (o instanceof long[]) s.append(toString((long[]) o));
            else if (o instanceof char[]) s.append(toString((char[]) o)); else if (o instanceof byte[]) s.append(toString((byte[]) o));
            else if (o instanceof double[]) s.append(toString((double[]) o)); else if (o instanceof boolean[]) s.append(toString((boolean[]) o));
            else s.append(String.valueOf(o));
        }
        return s.append(']').toString();
    }
}
