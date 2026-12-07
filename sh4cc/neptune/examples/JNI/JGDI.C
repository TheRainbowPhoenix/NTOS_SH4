/* JGDI.C: the native half of the Java package neptune.gdi (Window, Graphics): Win32 USER and GDI through JNI.
 *   cc -d jgdi          builds JGDI.DLL; keep it next to the Java program (or in \TC\JAVA\LIB)
 * Events go back to Java through Window.event(int kind, int a, int b, int c), see Window.java. */
#include <windows.h>
#include <jni.h>

#define MAXWIN 16
static struct {
    HWND hwnd;
    jobject win;
    jmethodID event, close;
} slots[MAXWIN];
static JNIEnv *genv;
static int registered;
static int nwindows;
static HPEN pen;
static HBRUSH brush;
static HGDIOBJ stock_null;
static COLORREF cur;

int WinMain(HINSTANCE h, HINSTANCE p, LPSTR cmd, int show)
{
    return 0;
}

static int slot_of(HWND h)
{
    int i;
    for (i = 0; i < MAXWIN; i++)
        if (slots[i].hwnd == h)
            return i;
    return -1;
}
static void send_event(int i, int kind, int a, int b, int c)
{
    jvalue v[4];
    v[0].value = kind;
    v[1].value = a;
    v[2].value = b;
    v[3].value = c;
    (*genv)->CallVoidMethodA(genv, slots[i].win, slots[i].event, v);
}
static LRESULT jgdi_proc(HWND h, UINT msg, WPARAM w, LPARAM l)
{
    int i = slot_of(h);
    PAINTSTRUCT ps;
    if (i < 0)
        return DefWindowProc(h, msg, w, l);
    switch (msg) {
    case WM_PAINT: {
        HDC dc = BeginPaint(h, &ps);
        send_event(i, 1, (int)dc, 0, 0);
        EndPaint(h, &ps);
        return 0;
    }
    case WM_LBUTTONDOWN:
        send_event(i, 2, (short)LOWORD(l), (short)(l >> 16), 0);
        return 0;
    case WM_LBUTTONUP:
        send_event(i, 3, (short)LOWORD(l), (short)(l >> 16), 0);
        return 0;
    case WM_MOUSEMOVE:
        send_event(i, 4, (short)LOWORD(l), (short)(l >> 16), 0);
        return 0;
    case WM_KEYDOWN:
        send_event(i, 5, (int)w, 0, 0);
        return 0;
    case WM_CHAR:
        send_event(i, 6, (int)w, 0, 0);
        return 0;
    case WM_TIMER:
        send_event(i, 7, 0, 0, 0);
        return 0;
    case WM_SIZE:
        send_event(i, 8, LOWORD(l), (l >> 16) & 0xFFFF, 0);
        return 0;
    case WM_CLOSE: {
        jvalue none[1];
        none[0].value = 0;
        if ((*genv)->CallIntMethodA(genv, slots[i].win, slots[i].close, none))
            DestroyWindow(h);
        return 0;
    }
    case WM_DESTROY:
        send_event(i, 10, 0, 0, 0);
        slots[i].hwnd = 0;
        if (--nwindows <= 0)
            PostQuitMessage(0);
        return 0;
    }
    return DefWindowProc(h, msg, w, l);
}

JNIEXPORT jint JNICALL Java_neptune_gdi_Native_createWindow(JNIEnv *env, jclass cls, jobject win, jstring title, jint x, jint y, jint cx, jint cy)
{
    const char *t;
    HWND h;
    jclass wc;
    int i;
    genv = env;
    if (!registered) {
        WNDCLASS c;
        c.style = CS_HREDRAW | CS_VREDRAW;
        c.lpfnWndProc = jgdi_proc;
        c.cbClsExtra = c.cbWndExtra = 0;
        c.hInstance = 0;
        c.hIcon = 0;
        c.hCursor = LoadCursor(0, IDC_ARROW);
        c.hbrBackground = (HBRUSH)(COLOR_WINDOW + 1);
        c.lpszMenuName = 0;
        c.lpszClassName = "JGDI";
        RegisterClass(&c);
        registered = 1;
    }
    for (i = 0; i < MAXWIN && slots[i].hwnd; i++)
        ;
    if (i == MAXWIN)
        return 0;
    wc = (*env)->GetObjectClass(env, win);
    slots[i].win = (*env)->NewGlobalRef(env, win);
    slots[i].event = (*env)->GetMethodID(env, wc, "event", "(IIII)V");
    slots[i].close = (*env)->GetMethodID(env, wc, "closeRequest", "()I");
    t = (*env)->GetStringUTFChars(env, title, 0);
    slots[i].hwnd = (HWND)1;                      /* so that messages sent while creating find the slot */
    h = CreateWindow("JGDI", t, WS_OVERLAPPEDWINDOW, x, y, cx, cy, 0, 0, 0, 0);
    (*env)->ReleaseStringUTFChars(env, title, t);
    slots[i].hwnd = h;
    if (h)
        nwindows++;
    return (jint)h;
}
JNIEXPORT void JNICALL Java_neptune_gdi_Native_show(JNIEnv *env, jclass cls, jint h, jboolean v)
{
    genv = env;
    ShowWindow((HWND)h, v ? SW_SHOW : SW_HIDE);
    if (v)
        UpdateWindow((HWND)h);
}
JNIEXPORT void JNICALL Java_neptune_gdi_Native_invalidate(JNIEnv *env, jclass cls, jint h)
{
    InvalidateRect((HWND)h, 0, 1);
}
JNIEXPORT void JNICALL Java_neptune_gdi_Native_destroy(JNIEnv *env, jclass cls, jint h)
{
    genv = env;
    DestroyWindow((HWND)h);
}
JNIEXPORT void JNICALL Java_neptune_gdi_Native_setTitle(JNIEnv *env, jclass cls, jint h, jstring s)
{
    const char *t = (*env)->GetStringUTFChars(env, s, 0);
    SetWindowText((HWND)h, t);
    (*env)->ReleaseStringUTFChars(env, s, t);
}
JNIEXPORT void JNICALL Java_neptune_gdi_Native_setTimer(JNIEnv *env, jclass cls, jint h, jint ms)
{
    if (ms > 0)
        SetTimer((HWND)h, 1, ms, 0);
    else
        KillTimer((HWND)h, 1);
}
JNIEXPORT jint JNICALL Java_neptune_gdi_Native_clientWidth(JNIEnv *env, jclass cls, jint h)
{
    RECT r;
    GetClientRect((HWND)h, &r);
    return r.right - r.left;
}
JNIEXPORT jint JNICALL Java_neptune_gdi_Native_clientHeight(JNIEnv *env, jclass cls, jint h)
{
    RECT r;
    GetClientRect((HWND)h, &r);
    return r.bottom - r.top;
}
JNIEXPORT void JNICALL Java_neptune_gdi_Native_messageLoop(JNIEnv *env, jclass cls)
{
    MSG m;
    genv = env;
    while (GetMessage(&m, 0, 0, 0)) {
        TranslateMessage(&m);
        DispatchMessage(&m);
        if ((*env)->ExceptionCheck(env))
            break;                                  /* an exception from a handler ends the loop and reaches the caller */
    }
}
JNIEXPORT void JNICALL Java_neptune_gdi_Native_quit(JNIEnv *env, jclass cls)
{
    PostQuitMessage(0);
}

/* ---- drawing: one pen and one brush of the current colour, selected into the context ---- */
JNIEXPORT void JNICALL Java_neptune_gdi_Native_setColor(JNIEnv *env, jclass cls, jint dc, jint rgb)
{
    HPEN np;
    HBRUSH nb;
    cur = RGB((rgb >> 16) & 255, (rgb >> 8) & 255, rgb & 255);
    np = CreatePen(PS_SOLID, 1, cur);
    nb = CreateSolidBrush(cur);
    SelectObject((HDC)dc, np);
    SelectObject((HDC)dc, nb);
    if (pen)
        DeleteObject(pen);
    if (brush)
        DeleteObject(brush);
    pen = np;
    brush = nb;
    SetTextColor((HDC)dc, cur);
    SetBkMode((HDC)dc, TRANSPARENT);
}
JNIEXPORT void JNICALL Java_neptune_gdi_Native_line(JNIEnv *env, jclass cls, jint dc, jint x1, jint y1, jint x2, jint y2)
{
    MoveToEx((HDC)dc, x1, y1, 0);
    LineTo((HDC)dc, x2, y2);
    SetPixel((HDC)dc, x2, y2, cur);
}
static HGDIOBJ hollow(HDC dc, int fill)
{
    return fill ? 0 : SelectObject(dc, GetStockObject(NULL_BRUSH));
}
static void unhollow(HDC dc, HGDIOBJ old)
{
    if (old)
        SelectObject(dc, old);
}
JNIEXPORT void JNICALL Java_neptune_gdi_Native_rect(JNIEnv *env, jclass cls, jint dc, jint x, jint y, jint w, jint h, jboolean fill)
{
    HGDIOBJ old = hollow((HDC)dc, fill);
    Rectangle((HDC)dc, x, y, x + w, y + h);
    unhollow((HDC)dc, old);
}
JNIEXPORT void JNICALL Java_neptune_gdi_Native_oval(JNIEnv *env, jclass cls, jint dc, jint x, jint y, jint w, jint h, jboolean fill)
{
    HGDIOBJ old = hollow((HDC)dc, fill);
    Ellipse((HDC)dc, x, y, x + w, y + h);
    unhollow((HDC)dc, old);
}
JNIEXPORT void JNICALL Java_neptune_gdi_Native_roundRect(JNIEnv *env, jclass cls, jint dc, jint x, jint y, jint w, jint h, jint aw, jint ah, jboolean fill)
{
    HGDIOBJ old = hollow((HDC)dc, fill);
    RoundRect((HDC)dc, x, y, x + w, y + h, aw, ah);
    unhollow((HDC)dc, old);
}
JNIEXPORT void JNICALL Java_neptune_gdi_Native_polygon(JNIEnv *env, jclass cls, jint dc, jarray xs, jarray ys, jint n, jboolean fill)
{
    POINT pts[40];
    jint *px = (*env)->GetIntArrayElements(env, xs, 0);
    jint *py = (*env)->GetIntArrayElements(env, ys, 0);
    int i;
    if (n > 40)
        n = 40;
    for (i = 0; i < n; i++) {
        pts[i].x = px[i];
        pts[i].y = py[i];
    }
    if (fill)
        Polygon((HDC)dc, pts, n);
    else {
        pts[n] = pts[0];
        Polyline((HDC)dc, pts, n + 1);
    }
}
JNIEXPORT void JNICALL Java_neptune_gdi_Native_text(JNIEnv *env, jclass cls, jint dc, jstring s, jint x, jint y)
{
    const char *t = (*env)->GetStringUTFChars(env, s, 0);
    int n = 0;
    while (t[n])
        n++;
    TextOut((HDC)dc, x, y, t, n);
    (*env)->ReleaseStringUTFChars(env, s, t);
}
JNIEXPORT jint JNICALL Java_neptune_gdi_Native_textWidth(JNIEnv *env, jclass cls, jint dc, jstring s)
{
    const char *t = (*env)->GetStringUTFChars(env, s, 0);
    int n = 0;
    SIZE sz;
    while (t[n])
        n++;
    GetTextExtentPoint((HDC)dc, t, n, &sz);
    (*env)->ReleaseStringUTFChars(env, s, t);
    return sz.cx;
}
JNIEXPORT void JNICALL Java_neptune_gdi_Native_pixel(JNIEnv *env, jclass cls, jint dc, jint x, jint y, jint rgb)
{
    SetPixel((HDC)dc, x, y, RGB((rgb >> 16) & 255, (rgb >> 8) & 255, rgb & 255));
}

JNI_TABLE_BEGIN
    JNI_NATIVE(Java_neptune_gdi_Native_createWindow)
    JNI_NATIVE(Java_neptune_gdi_Native_show)
    JNI_NATIVE(Java_neptune_gdi_Native_invalidate)
    JNI_NATIVE(Java_neptune_gdi_Native_destroy)
    JNI_NATIVE(Java_neptune_gdi_Native_setTitle)
    JNI_NATIVE(Java_neptune_gdi_Native_setTimer)
    JNI_NATIVE(Java_neptune_gdi_Native_clientWidth)
    JNI_NATIVE(Java_neptune_gdi_Native_clientHeight)
    JNI_NATIVE(Java_neptune_gdi_Native_messageLoop)
    JNI_NATIVE(Java_neptune_gdi_Native_quit)
    JNI_NATIVE(Java_neptune_gdi_Native_setColor)
    JNI_NATIVE(Java_neptune_gdi_Native_line)
    JNI_NATIVE(Java_neptune_gdi_Native_rect)
    JNI_NATIVE(Java_neptune_gdi_Native_oval)
    JNI_NATIVE(Java_neptune_gdi_Native_roundRect)
    JNI_NATIVE(Java_neptune_gdi_Native_polygon)
    JNI_NATIVE(Java_neptune_gdi_Native_text)
    JNI_NATIVE(Java_neptune_gdi_Native_textWidth)
    JNI_NATIVE(Java_neptune_gdi_Native_pixel)
JNI_TABLE_END
