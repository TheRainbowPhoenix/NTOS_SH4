import neptune.gdi.*;

/** Mandelbrot in 16.16 fixed point, drawn row by row with runs of equal colour.  Timer events repaint; tap to zoom in at that point. */
public class BtuMandel extends Window {
    int cx = -32768 * 1, cy = 0, scale = 3 * 65536;   // centre and width of the view, 16.16
    static final int[] PAL = {0x000000, 0x1B1B8F, 0x2040D0, 0x20A0E0, 0x40E0C0, 0x80F060, 0xF0F020, 0xF08020, 0xE02020, 0x901060};

    BtuMandel() { super("Mandelbrot (BTU)", 4, 4, 320, 240); }

    /** The whole inner loop in one method on locals and an int[]: the unit runs it natively, it hands back only the invokes and getfields. */
    static void render(int[] out, int w, int h, int step, int cx, int cy, int pw, int max) {
        int k = 0;
        for (int y = 0; y < h; y += step) {
            int ci = cy + (y - h / 2) * pw;
            for (int x = 0; x < w; x += step) {
                int cr = cx + (x - w / 2) * pw, zr = 0, zi = 0, n = 0;
                while (n < max) {
                    int zr2 = (int) (((long) zr * zr) >> 16), zi2 = (int) (((long) zi * zi) >> 16);
                    if (zr2 + zi2 > 4 * 65536) break;
                    zi = (int) (((long) zr * zi) >> 15) + ci;
                    zr = zr2 - zi2 + cr;
                    n++;
                }
                out[k++] = n;
            }
        }
    }
    int[] iters;
    protected void paint(Graphics g) {
        int w = getWidth(), h = getHeight() - 14, step = 2;
        int pw = scale / w, cols = (w + step - 1) / step, rows = (h + step - 1) / step;
        if (iters == null || iters.length != cols * rows) iters = new int[cols * rows];
        long t = System.nanoTime() / 1000;
        render(iters, w, h, step, cx, cy, pw, 30);
        long t1 = System.nanoTime() / 1000;
        int[] pal = PAL, it = iters;
        for (int y = 0, k = 0; y < h; y += step) {
            int run = 0, last = -1;
            for (int x = 0; x <= w; x += step) {
                int c = x < w ? pal[it[k++] % 10] : -2;
                if (c != last) {
                    if (last >= 0) { g.setColor(last); g.fillRect(run, y, x - run, step); }
                    run = x; last = c;
                }
            }
        }
        long t2 = System.nanoTime() / 1000;
        g.setColor(0); g.drawString("compute " + (t1 - t) + " ms, draw " + (t2 - t1) + " ms   tap: zoom", 4, h);
    }
    protected void mouseDown(int x, int y) {
        int w = getWidth(), h = getHeight() - 14, pw = scale / w;
        cx += (x - w / 2) * pw; cy += (y - h / 2) * pw; scale /= 2;
        repaint();
    }
    public static void main(String[] a) { new BtuMandel().show(); Window.run(); }
}
