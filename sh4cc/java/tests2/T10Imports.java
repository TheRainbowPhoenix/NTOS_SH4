import static java.lang.Math.*;
import static java.lang.Integer.MAX_VALUE;
import static java.lang.Integer.parseInt;
import java.util.*;

public class T10Imports {
    interface D { default int twice(int x) { return x * 2; } }
    static class R implements D { }
    @Deprecated static int old() { return 7; }
    static class Res implements java.io.Closeable {
        public void close() { System.out.println("closed"); }
    }
    public static void main(String[] a) throws Exception {
        System.out.println(max(3, 9) + " " + min(2, -1) + " " + abs(-4) + " " + MAX_VALUE + " " + parseInt("42") + " " + new R().twice(4) + " " + old());
        System.out.println((int) floor(2.7) + " " + (int) sqrt(144.0) + " " + (long) pow(2, 20));
        Res r = new Res();
        try { System.out.println("body"); } finally { r.close(); }
    }
}
