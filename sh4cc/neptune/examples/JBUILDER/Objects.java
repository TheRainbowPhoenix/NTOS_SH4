interface Shape { double area(); default String kind() { return "shape"; } }
abstract class Base implements Shape {
    static int created;
    protected final String name;
    Base(String name) { this.name = name; created++; }
    public abstract double area();
    public String toString() { return name + "[" + kind() + ", area=" + area() + "]"; }
}
class Circle extends Base {
    final double r;
    Circle(double r) { super("circle"); this.r = r; }
    public double area() { return 3 * r * r; }
    public String kind() { return "round"; }
}
class Rect extends Base {
    final int w, h;
    Rect(int w, int h) { super("rect"); this.w = w; this.h = h; }
    public double area() { return w * h; }
}
class Square extends Rect {
    Square(int s) { super(s, s); }
    public String toString() { return "Square:" + super.toString(); }
}
class Counter {
    static int instances = 0;
    static final int[] TABLE;
    static { TABLE = new int[5]; for (int i = 0; i < 5; i++) TABLE[i] = i * i; System.out.println("Counter <clinit>"); }
    int value;
    Counter next;
    Counter() { instances++; }
    Counter inc() { value++; return this; }
    @Override public boolean equals(Object o) { return o instanceof Counter && ((Counter) o).value == value; }
    @Override public int hashCode() { return value * 17; }
}
class Point implements Comparable<Point> {
    int x, y;
    Point(int x, int y) { this.x = x; this.y = y; }
    public int compareTo(Point o) { return x != o.x ? x - o.x : y - o.y; }
    public String toString() { return "(" + x + "," + y + ")"; }
}
public class Objects {
    static long lstatic = 1234567890123L;
    static double dstatic = 2.5;
    public static void main(String[] args) {
        Shape[] shapes = { new Circle(2), new Rect(3, 4), new Square(5) };
        double total = 0;
        for (Shape s : shapes) { System.out.println(s); total += s.area(); }
        System.out.println("total " + total + " created " + Base.created);
        System.out.println("before Counter");
        Counter c = new Counter();
        c.inc().inc().inc();
        Counter d = new Counter().inc().inc().inc();
        System.out.println(c.equals(d) + " " + (c == d) + " " + (c.hashCode() == d.hashCode()) + " " + Counter.instances + " " + Counter.TABLE[4]);
        Counter head = null;
        for (int i = 0; i < 10; i++) { Counter n = new Counter(); n.value = i; n.next = head; head = n; }
        int sum = 0;
        for (Counter p = head; p != null; p = p.next) sum += p.value;
        System.out.println("list sum " + sum);
        Object o = shapes[2];
        System.out.println((o instanceof Rect) + " " + (o instanceof Circle) + " " + (o instanceof Shape) + " " + (o instanceof Square));
        try { Circle bad = (Circle) o; System.out.println(bad); } catch (ClassCastException e) { System.out.println("CCE"); }
        Point[] pts = { new Point(3, 1), new Point(1, 2), new Point(3, 0), new Point(2, 9) };
        java.util.Arrays.sort(pts);
        System.out.println(java.util.Arrays.toString(pts));
        lstatic += 1; dstatic *= 3;
        System.out.println(lstatic + " " + dstatic);
        Object[] objs = { "str", Integer.valueOf(5), new int[0], null };
        for (Object x : objs) System.out.println(x instanceof String ? "String" : x instanceof Integer ? "Integer" : x == null ? "null" : "other");
        StringBuilder sb = new StringBuilder();
        Runnable r = new Runnable() { public void run() { System.out.println("anonymous run"); } };
        r.run();
        System.out.println(new Object() { public String toString() { return "anon toString"; } });
    }
}
