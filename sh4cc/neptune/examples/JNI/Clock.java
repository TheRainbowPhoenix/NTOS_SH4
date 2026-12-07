import neptune.gdi.*;

/** A Java program drawing with Win32 GDI: a clock face with a moving hand, a bouncing ball, click to add dots. */
public class Clock extends Window {
    int tick, bx = 40, by = 60, dx = 3, dy = 2;
    int[] dotx = new int[32], doty = new int[32];
    int dots;

    Clock() { super("Java GDI", 8, 8, 300, 220); setTimer(100); }

    protected void paint(Graphics g) {
        int w = getWidth(), h = getHeight();
        g.setColor(0x000080);
        g.drawString("Java " + System.getProperty("java.version", "") + " + Win32 GDI", 6, 4);
        int cx = w / 2, cy = h / 2 + 8, r = Math.min(w, h) / 3;
        g.setColor(Graphics.LIGHT_GRAY);
        g.fillOval(cx - r, cy - r, 2 * r, 2 * r);
        g.setColor(Graphics.BLACK);
        g.drawOval(cx - r, cy - r, 2 * r, 2 * r);
        for (int i = 0; i < 12; i++) {
            double a = i * Math.PI / 6;
            g.drawLine(cx + (int) (Math.sin(a) * r * 0.85), cy - (int) (Math.cos(a) * r * 0.85),
                       cx + (int) (Math.sin(a) * r * 0.97), cy - (int) (Math.cos(a) * r * 0.97));
        }
        double a = tick * Math.PI / 30;
        g.setColor(Graphics.RED);
        g.drawLine(cx, cy, cx + (int) (Math.sin(a) * r * 0.8), cy - (int) (Math.cos(a) * r * 0.8));
        g.setColor(Graphics.BLUE);
        g.fillRect(bx, by, 10, 10);
        g.setColor(Graphics.GREEN);
        for (int i = 0; i < dots; i++) g.fillOval(dotx[i] - 3, doty[i] - 3, 7, 7);
        g.setColor(Graphics.BLACK);
        g.drawString("click: dot  key: " + (char) lastKey, 6, h - 16);
    }
    int lastKey = '-';
    protected void timer() {
        tick++;
        bx += dx; by += dy;
        if (bx < 0 || bx > getWidth() - 10) dx = -dx;
        if (by < 20 || by > getHeight() - 30) dy = -dy;
        repaint();
    }
    protected void mouseDown(int x, int y) {
        if (dots < dotx.length) { dotx[dots] = x; doty[dots++] = y; }
        repaint();
    }
    protected void keyTyped(char c) { lastKey = c; repaint(); }

    public static void main(String[] args) {
        new Clock().show();
        Window.run();
        System.out.println("window closed");
    }
}
