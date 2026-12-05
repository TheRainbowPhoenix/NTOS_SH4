import java.util.*;

public class T02Classes {
    private int secret = 42;
    private static int sscret = 7;
    private int bump() { return ++secret; }

    class Inner {
        int v = secret + 1;
        int peek() { return secret + bump() + sscret; }
        class Deep { int all() { return v + secret + T02Classes.this.secret; } }
    }
    static class Nested {
        private int hidden = 5;
        static int sx = 9;
    }
    interface Greeter { String greet(String n); }
    static class Base {
        String who() { return "base"; }
        String hello() { return "hello from " + who(); }
    }
    static class Derived extends Base {
        String who() { return "derived"; }
        String hello() { return super.hello() + "!"; }
    }
    Greeter make(final String prefix) {
        final int times = 2;
        return new Greeter() {
            int calls = 0;
            public String greet(String n) {
                calls++;
                StringBuffer sb = new StringBuffer();
                for (int i = 0; i < times; i++) sb.append(prefix).append(' ').append(n).append(calls).append(';');
                return sb.toString() + secret;
            }
        };
    }
    static Runnable counterTask(final int[] box) {
        class Local implements Runnable {
            int local = 100;
            public void run() { box[0] += local; local++; }
        }
        return new Local();
    }
    static int staticOrder;
    static { staticOrder = 1; System.out.println("static init T02Classes"); }
    int inited;
    { inited = 11; }
    T02Classes() { inited += 1; }
    T02Classes(int extra) { this(); inited += extra; }

    public static void main(String[] args) {
        T02Classes o = new T02Classes(5);
        System.out.println(o.inited + " " + staticOrder);
        T02Classes.Inner in = o.new Inner();
        System.out.println(in.v + " " + in.peek());
        T02Classes.Inner.Deep deep = in.new Deep();
        System.out.println(deep.all());
        Nested n = new Nested();
        n.hidden += Nested.sx;
        System.out.println(n.hidden);
        Base b = new Derived();
        System.out.println(b.hello());
        Greeter g = o.make("hi");
        System.out.println(g.greet("bob"));
        System.out.println(g.greet("amy"));
        int[] box = {1};
        Runnable r = counterTask(box);
        r.run(); r.run();
        System.out.println(box[0]);
        Object anon = new Object() { public String toString() { return "anon-" + sscret; } };
        System.out.println(anon);
        Comparable<String> cmp = new Comparable<String>() { public int compareTo(String s) { return s.length(); } };
        System.out.println(cmp.compareTo("abcd"));
    }
}
