package neptune.gdi;

/** The natives of JGDI.DLL (sh4cc/neptune/examples/JNI/JGDI.C): Win32 USER and GDI through JNI. */
final class Native {
    static boolean loaded;
    static synchronized void load() {
        if (!loaded) { System.loadLibrary("jgdi"); loaded = true; }
    }
    static native int createWindow(Window w, String title, int x, int y, int cx, int cy);
    static native void show(int hwnd, boolean visible);
    static native void invalidate(int hwnd);
    static native void destroy(int hwnd);
    static native void setTitle(int hwnd, String title);
    static native void setTimer(int hwnd, int ms);
    static native int clientWidth(int hwnd);
    static native int clientHeight(int hwnd);
    static native void messageLoop();
    static native void quit();
    // drawing, on the device context a paint event carries
    static native void setColor(int hdc, int rgb);
    static native void line(int hdc, int x1, int y1, int x2, int y2);
    static native void rect(int hdc, int x, int y, int w, int h, boolean fill);
    static native void oval(int hdc, int x, int y, int w, int h, boolean fill);
    static native void roundRect(int hdc, int x, int y, int w, int h, int aw, int ah, boolean fill);
    static native void polygon(int hdc, int[] xs, int[] ys, int n, boolean fill);
    static native void text(int hdc, String s, int x, int y);
    static native int textWidth(int hdc, String s);
    static native void pixel(int hdc, int x, int y, int rgb);
}
