import neptune.gdi.*;

/** Sorting bars: each timer tick runs a slice of an insertion sort over an int[], then redraws the bars. */
public class BtuSort extends Window {
    int[] a = new int[80];
    int i = 1, j, v, state, rounds;
    int x = 99;

    BtuSort() { super("Sort (BTU)", 4, 4, 320, 240); shuffle(); setTimer(10); }
    void shuffle() {
        for (int k = 0; k < a.length; k++) { x = x * 1103515245 + 12345; a[k] = 8 + ((x >>> 16) % 190); }
        i = 1; state = 0; rounds++;
    }
    protected void timer() {
        for (int steps = 0; steps < 300; steps++) {
            if (i >= a.length) { if (state++ > 20) shuffle(); break; }
            v = a[i]; j = i - 1;
            while (j >= 0 && a[j] > v) { a[j + 1] = a[j]; j--; }
            a[j + 1] = v;
            i++;
        }
        repaint();
    }
    protected void paint(Graphics g) {
        int bw = getWidth() / a.length, hh = getHeight();
        for (int k = 0; k < a.length; k++) {
            g.setColor(k < i ? 0x2060D0 : 0xD06020);
            g.fillRect(k * bw, hh - a[k], bw - 1, a[k]);
        }
        g.setColor(0); g.drawString("run " + rounds, 4, 2);
    }
    public static void main(String[] args) { new BtuSort().show(); Window.run(); }
}
