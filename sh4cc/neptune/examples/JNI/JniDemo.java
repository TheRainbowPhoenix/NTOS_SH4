public class JniDemo {
    static { System.loadLibrary("jnidemo"); }
    int value = 21;
    static native int add(int a, int b);
    static native int sum(int[] a);
    static native String reverse(String s);
    static native void squares(int[] out);
    static native void fail(String why);
    native int twice();
    static void report(int v) { System.out.println("  callback from C: " + v); }
    public static void main(String[] args) {
        System.out.println("add(40, 2) = " + add(40, 2));
        System.out.println("sum = " + sum(new int[] { 1, 2, 3, 4, 5 }));
        System.out.println("reverse = " + reverse("Neptune"));
        int[] sq = new int[4];
        squares(sq);
        System.out.println("squares = " + sq[0] + " " + sq[1] + " " + sq[2] + " " + sq[3]);
        System.out.println("twice = " + new JniDemo().twice());
        try { fail("from native code"); } catch (IllegalStateException e) { System.out.println("caught: " + e.getMessage()); }
    }
}
