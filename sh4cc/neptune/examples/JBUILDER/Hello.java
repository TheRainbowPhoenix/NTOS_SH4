public class Hello {
    public static void main(String[] args) {
        System.out.println("Hello from the BTU JVM!");
        int a = 6, b = 7;
        System.out.println("6 * 7 = " + (a * b));
        long sum = 0;
        for (int i = 0; i < 1000; i++) sum += i * i;
        System.out.println("sum of squares below 1000 = " + sum);
        System.out.println(args.length);
    }
}
