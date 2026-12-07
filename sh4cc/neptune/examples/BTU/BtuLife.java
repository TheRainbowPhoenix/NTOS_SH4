import neptune.gdi.*;

/** Conway's Life on a torus with int[] rows; every timer tick is one generation, the title shows generations per second. */
public class BtuLife extends Window {
    static final int W = 64, H = 40;
    int[] cur = new int[W * H], nxt = new int[W * H];
    int gen, ticks;
    long start, stepUs;

    BtuLife() {
        super("Life", 4, 4, 320, 240);
        int x = 7;
        for (int i = 0; i < cur.length; i++) { x = x * 1103515245 + 12345; cur[i] = ((x >>> 16) & 3) == 0 ? 1 : 0; }
        start = (System.nanoTime() / 1000);
        setTimer(10);
    }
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
    protected void timer() {
        long t0 = System.nanoTime();
        step();
        stepUs += System.nanoTime() - t0;
        if ((gen & 7) == 0) {
            long s = (System.nanoTime() / 1000) - start;
            setTitle("Life 64x40 gen " + gen + "  step " + (stepUs / gen / 1000) + " ms  (" + (gen * 1000L / (s + 1)) + " gen/s with paint)");
        }
        repaint();
    }
    protected void paint(Graphics g) {
        int w = getWidth() / W, h = (getHeight() - 2) / H, s = Math.min(w, h);
        g.setColor(0x20A020);
        for (int y = 0; y < H; y++)
            for (int x = 0; x < W; x++)
                if (cur[y * W + x] != 0) g.fillRect(x * s, y * s, s, s);
    }
    public static void main(String[] a) { BtuLife l = new BtuLife(); l.show(); Window.run(); }
}
