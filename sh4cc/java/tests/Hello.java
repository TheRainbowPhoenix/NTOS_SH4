public class Hello extends Object implements Runnable {
    static final int N = 3;
    private int count;
    public Hello(int c) { count = c; }
    public void run() {
        for (int i = 0; i < N; i++)
            System.out.println("hello " + i);
    }
    public static void main(String[] args) { new Hello(1).run(); }
}
