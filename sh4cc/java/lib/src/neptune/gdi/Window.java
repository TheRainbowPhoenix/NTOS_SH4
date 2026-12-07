package neptune.gdi;

/**
 * A top-level window with Win32 behind it. Override the event methods, call show(), then Window.run():
 *
 *   class Hello extends Window {
 *       Hello() { super("Hello", 10, 10, 300, 200); }
 *       protected void paint(Graphics g) { g.drawString("Hello from Java", 20, 20); }
 *       public static void main(String[] a) { new Hello().show(); Window.run(); }
 *   }
 */
public class Window {
    static final int PAINT = 1, MOUSE_DOWN = 2, MOUSE_UP = 3, MOUSE_MOVE = 4, KEY_DOWN = 5, CHAR = 6, TIMER = 7, SIZE = 8, CLOSE = 9, DESTROY = 10;
    private static final Window[] windows = new Window[16];     // keeps the windows reachable while the native loop runs
    private int hwnd;

    public Window(String title, int x, int y, int width, int height) {
        Native.load();
        hwnd = Native.createWindow(this, title, x, y, width, height);
        if (hwnd == 0) throw new IllegalStateException("cannot create the window");
        for (int i = 0; i < windows.length; i++)
            if (windows[i] == null) { windows[i] = this; break; }
    }
    public void show() { Native.show(hwnd, true); }
    public void hide() { Native.show(hwnd, false); }
    public void repaint() { Native.invalidate(hwnd); }
    public void setTitle(String t) { Native.setTitle(hwnd, t); }
    /** a timer event every ms milliseconds (0 stops it) */
    public void setTimer(int ms) { Native.setTimer(hwnd, ms); }
    public int getWidth() { return Native.clientWidth(hwnd); }
    public int getHeight() { return Native.clientHeight(hwnd); }
    public void dispose() { Native.destroy(hwnd); }
    /** the message loop: returns when the last window is closed */
    public static void run() { Native.load(); Native.messageLoop(); }
    public static void quit() { Native.quit(); }

    protected void paint(Graphics g) { }
    protected void mouseDown(int x, int y) { }
    protected void mouseUp(int x, int y) { }
    protected void mouseMove(int x, int y) { }
    protected void keyDown(int virtualKey) { }
    protected void keyTyped(char c) { }
    protected void timer() { }
    protected void resized(int width, int height) { }
    /** return false to keep the window open */
    protected boolean closing() { return true; }

    // called from JGDI.DLL
    final void event(int kind, int a, int b, int c) {
        switch (kind) {
            case PAINT: paint(new Graphics(a)); break;
            case MOUSE_DOWN: mouseDown(a, b); break;
            case MOUSE_UP: mouseUp(a, b); break;
            case MOUSE_MOVE: mouseMove(a, b); break;
            case KEY_DOWN: keyDown(a); break;
            case CHAR: keyTyped((char) a); break;
            case TIMER: timer(); break;
            case SIZE: resized(a, b); break;
            case DESTROY:
                for (int i = 0; i < windows.length; i++) if (windows[i] == this) windows[i] = null;
                break;
        }
    }
    final int closeRequest() { return closing() ? 1 : 0; }
}
