package neptune.gdi;

/** Drawing on the device context of one paint event (Win32 GDI). Colours are 0xRRGGBB. */
public final class Graphics {
    public static final int BLACK = 0x000000, WHITE = 0xFFFFFF, RED = 0xFF0000, GREEN = 0x00FF00, BLUE = 0x0000FF,
        YELLOW = 0xFFFF00, CYAN = 0x00FFFF, MAGENTA = 0xFF00FF, GRAY = 0x808080, LIGHT_GRAY = 0xC0C0C0;
    private final int hdc;
    private int color;

    Graphics(int hdc) {
        this.hdc = hdc;
        setColor(BLACK);
    }
    public void setColor(int rgb) {
        color = rgb & 0xFFFFFF;
        Native.setColor(hdc, color);
    }
    public int getColor() { return color; }
    public void drawLine(int x1, int y1, int x2, int y2) { Native.line(hdc, x1, y1, x2, y2); }
    public void drawRect(int x, int y, int w, int h) { Native.rect(hdc, x, y, w, h, false); }
    public void fillRect(int x, int y, int w, int h) { Native.rect(hdc, x, y, w, h, true); }
    public void drawOval(int x, int y, int w, int h) { Native.oval(hdc, x, y, w, h, false); }
    public void fillOval(int x, int y, int w, int h) { Native.oval(hdc, x, y, w, h, true); }
    public void drawRoundRect(int x, int y, int w, int h, int aw, int ah) { Native.roundRect(hdc, x, y, w, h, aw, ah, false); }
    public void fillRoundRect(int x, int y, int w, int h, int aw, int ah) { Native.roundRect(hdc, x, y, w, h, aw, ah, true); }
    public void drawPolygon(int[] xs, int[] ys, int n) { Native.polygon(hdc, xs, ys, n, false); }
    public void fillPolygon(int[] xs, int[] ys, int n) { Native.polygon(hdc, xs, ys, n, true); }
    public void drawString(String s, int x, int y) { Native.text(hdc, s, x, y); }
    public int stringWidth(String s) { return Native.textWidth(hdc, s); }
    public void setPixel(int x, int y) { Native.pixel(hdc, x, y, color); }
}
