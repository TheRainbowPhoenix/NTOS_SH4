public class BtuTiny {
    static final int W = 64, H = 40;
    int[] cur = new int[W * H], nxt = new int[W * H];
    int gen;
    static int rem(int a, int b) { return a % b; }
    void step() {
        int[] c = cur, n2 = nxt;                       /* fields into locals: the unit runs array code natively, getfield would hand the opcode back */
        for (int y = 0; y < H; y++) {
            int ym = ((y + H - 1) % H) * W, y0 = y * W, yp = ((y + 1) % H) * W;
            for (int x = 0; x < W; x++) {
                int xm = (x + W - 1) % W, xp = (x + 1) % W;
                int n = c[ym + xm] + c[ym + x] + c[ym + xp] + c[y0 + xm] + c[y0 + xp] + c[yp + xm] + c[yp + x] + c[yp + xp];
                n2[y0 + x] = (n == 3 || (n == 2 && c[y0 + x] != 0)) ? 1 : 0;
            }
        }
        cur = n2; nxt = c;
        gen++;
    }
    public static void main(String[] a) {
        System.out.println("rem " + rem(17, 5));
        BtuTiny l = new BtuTiny();
        int x = 7;
        for (int i = 0; i < l.cur.length; i++) { x = x * 1103515245 + 12345; l.cur[i] = ((x >>> 16) & 3) == 0 ? 1 : 0; }
        System.out.println("init");
        for (int g = 0; g < 3; g++) l.step();
        int c = 0;
        for (int i = 0; i < l.cur.length; i++) c += l.cur[i];
        System.out.println("alive " + c);
        long start = System.nanoTime() / 1000;
        for (int g = 0; g < 40; g++) {
            l.step();
            if ((l.gen & 7) == 0) {
                long s = System.nanoTime() / 1000 - start;
                String t = "Life (BTU) gen " + l.gen + "  " + (l.gen * 1000L / (s + 1)) + " gen/s";
                System.out.println(t);
            }
        }
        c = 0;
        for (int i = 0; i < l.cur.length; i++) c += l.cur[i];
        System.out.println("alive after " + l.gen + " = " + c);
        int w = 320 / W, h = (240 - 2) / H, s2 = Math.min(w, h);
        System.out.println("cell " + s2);
    }
}
