public class Gc {
    static class Node { int v; Node l, r; Node(int v) { this.v = v; } }
    static Node build(int d, int v) {
        if (d == 0) return new Node(v);
        Node n = new Node(v);
        n.l = build(d - 1, v * 2);
        n.r = build(d - 1, v * 2 + 1);
        return n;
    }
    static long sum(Node n) { return n == null ? 0 : n.v + sum(n.l) + sum(n.r); }
    public static void main(String[] args) {
        Node keep = build(12, 1);
        long total = 0;
        for (int round = 0; round < 40; round++) {
            Node tmp = build(10, round);
            total += sum(tmp);
            int[] junk = new int[2000 + round];
            junk[junk.length - 1] = round;
            total += junk[junk.length - 1];
            String s = "";
            for (int i = 0; i < 30; i++) s = s + i;
            total += s.length();
        }
        System.out.println("total " + total + " keep " + sum(keep));
        Object[] hold = new Object[100];
        for (int i = 0; i < 100000; i++) {
            hold[i % 100] = new int[i % 50];
        }
        int n = 0;
        for (Object o : hold) n += ((int[]) o).length;
        System.out.println("hold " + n + " keep again " + sum(keep));
    }
}
