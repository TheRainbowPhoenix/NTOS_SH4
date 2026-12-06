import java.lang.reflect.*;
import java.util.regex.*;
import java.util.*;

public class T15Reflect {
    public static class Point {
        public int x; private int y = 7; public static int count = 3; public String name = "pt"; public long big = 1L << 40; public double d = 2.5;
        public Point() { }
        public Point(int x, int y) { this.x = x; this.y = y; count++; }
        public int sum(int a, long b) { return x + y + a + (int) b; }
        public static String hello(String s, double d) { return "hello " + s + " " + d; }
        public void boom() { throw new IllegalStateException("boom"); }
        public String toString() { return "Point(" + x + "," + y + ")"; }
    }
    interface Shape { double area(); }
    static class Sq implements Shape { public double area() { return 4.0; } }
    public static void main(String[] args) throws Exception {
        Class<?> c = Class.forName("T15Reflect$Point");
        System.out.println(c.getName() + " " + Modifier.isPublic(c.getModifiers()));
        Constructor<?> k = c.getConstructor(int.class, int.class);
        Object p = k.newInstance(3, 4);
        System.out.println(p + " " + Point.count);
        Method m = c.getMethod("sum", int.class, long.class);
        System.out.println(m.invoke(p, 10, 100L) + " " + m.getReturnType() + " " + Arrays.toString(m.getParameterTypes()));
        Method h = c.getMethod("hello", String.class, double.class);
        System.out.println(h.invoke(null, "w", 1.5));
        Field f = c.getField("x");
        f.set(p, 42);
        System.out.println(f.get(p) + " " + f.getType() + " " + f.getInt(p));
        Field y = c.getDeclaredField("y"); y.setAccessible(true);
        System.out.println(Modifier.toString(y.getModifiers()) + " " + y.get(p));
        c.getField("name").set(p, "renamed"); System.out.println(c.getField("name").get(p));
        c.getField("big").set(p, 99L); System.out.println(c.getField("big").getLong(p) + " " + c.getField("d").getDouble(p));
        try { c.getMethod("boom").invoke(p); } catch (InvocationTargetException e) { System.out.println("ITE " + e.getCause()); }
        try { c.getMethod("nope"); } catch (NoSuchMethodException e) { System.out.println("NSME"); }
        try { m.invoke(p, "bad", 1L); } catch (IllegalArgumentException e) { System.out.println("IAE"); }
        TreeSet<String> names = new TreeSet<String>();
        for (Method mm : c.getDeclaredMethods()) names.add(mm.getName());
        System.out.println(names);
        names.clear();
        for (Field ff : c.getDeclaredFields()) names.add(ff.getName());
        System.out.println(names);
        Object arr = Array.newInstance(int.class, 3);
        Array.set(arr, 1, 5); System.out.println(Array.getLength(arr) + " " + Array.get(arr, 1) + " " + arr.getClass().getName() + " " + arr.getClass().getComponentType());
        String[] sa = (String[]) Array.newInstance(String.class, 2); sa[0] = "s"; System.out.println(sa.getClass().getSimpleName() + sa.length);
        System.out.println(Shape.class.isAssignableFrom(Sq.class) + " " + Sq.class.getInterfaces().length + " " + int.class.isPrimitive() + " " + Shape.class.isInterface());
        System.out.println(Integer.class.getMethod("intValue").invoke(Integer.valueOf(77)));

        // regex
        Pattern pt = Pattern.compile("(\\w+)@(\\w+)\\.com");
        Matcher mt = pt.matcher("mail bob@site.com and amy@corp.com now");
        while (mt.find()) System.out.println(mt.group() + " user=" + mt.group(1) + " host=" + mt.group(2) + " at " + mt.start() + "-" + mt.end());
        System.out.println("a1b22c333".replaceAll("\\d+", "#") + " " + "a1b22c333".replaceFirst("(\\d)(\\d)", "$2$1") + " " + "x,y;;z".split("[,;]").length + " " + Arrays.toString("a:b:c:d".split(":", 3)));
        System.out.println("2024-05-06".matches("\\d{4}-\\d{2}-\\d{2}") + " " + Pattern.matches("[a-c]+", "abd") + " " + "Hello World".replaceAll("(?i)o", "0"));
        Matcher nm = Pattern.compile("(?<k>\\w+)=(?<v>\\d+)").matcher("a=1,b=22");
        StringBuffer sb = new StringBuffer();
        while (nm.find()) nm.appendReplacement(sb, "${v}:${k}");
        nm.appendTail(sb); System.out.println(sb);
        System.out.println("Hello".regionMatches(true, 1, "ELL", 0, 3));
    }
}
