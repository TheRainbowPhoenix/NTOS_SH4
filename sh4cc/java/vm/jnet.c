/* java.net.Net: the native half of java.net (sockets, DNS). Included by jlib4.c.
 * One non-blocking back end per platform returns the NS_* codes of drivers/net/netstack.h (NS_AGAIN = -1 means
 * "not yet"); the blocking, timeouts and the Java exceptions are built on top, once, in this file and in java/net/*.java.
 *   PC build (J_POSIX): BSD sockets.      Device: the net.sys driver (\??\NET), see sdk/include/neptuneio.h.
 * Addresses are the 32 bits of the IPv4 address in an int, ports plain ints. */
#define JN_AGAIN (-1)
#define JN_ERR (-2)
#define JN_REFUSED (-3)
#define JN_UNREACH (-4)
#define JN_INUSE (-5)
#define JN_RESET (-6)
#define JN_BADSOCK (-7)
#define JN_NOMEM (-8)
#define JN_TIMEDOUT (-9)
#define JN_NOHOST (-10)
#define JN_NOTCONN (-11)
#define JN_INVAL (-12)

#if defined(J_POSIX) && defined(_WIN32)
/* a Windows host build of the tools has no sockets here: every call says "unreachable" */
static unsigned jn_ms(void) { return (unsigned)clock(); }
static void jn_sleep(void) { }
#define JB_NONE(name, args) static int name args { return JN_UNREACH; }
JB_NONE(jb_socket, (int k)) JB_NONE(jb_bind, (int s, int i, int p)) JB_NONE(jb_listen, (int s, int n)) JB_NONE(jb_accept, (int s, int *i, int *p))
JB_NONE(jb_connect, (int s, int i, int p)) JB_NONE(jb_cstatus, (int s)) JB_NONE(jb_send, (int s, const void *p, int n))
JB_NONE(jb_recv, (int s, void *p, int n)) JB_NONE(jb_sendto, (int s, const void *p, int n, int i, int q))
JB_NONE(jb_recvfrom, (int s, void *p, int n, int *i, int *q)) JB_NONE(jb_avail, (int s)) JB_NONE(jb_shutdown, (int s)) JB_NONE(jb_close, (int s))
JB_NONE(jb_info, (int s, int *o)) JB_NONE(jb_resolve, (const char *h, int *i)) JB_NONE(jb_status, (int *o)) JB_NONE(jb_config, (int a, int b, int c))
JB_NONE(jb_ping, (int i, int q))
#elif defined(J_POSIX)
#include <errno.h>
#include <fcntl.h>
#include <sys/socket.h>
#include <sys/ioctl.h>
#include <netinet/in.h>
#include <arpa/inet.h>
#include <netdb.h>
#include <poll.h>
#include <time.h>

static int jn_errno(void)
{
    switch (errno) {
    case EAGAIN: case EINPROGRESS: case EINTR: return JN_AGAIN;
    case ECONNREFUSED: return JN_REFUSED;
    case ENETUNREACH: case EHOSTUNREACH: case ENETDOWN: return JN_UNREACH;
    case EADDRINUSE: case EADDRNOTAVAIL: return JN_INUSE;
    case ECONNRESET: case EPIPE: case ECONNABORTED: return JN_RESET;
    case EBADF: case ENOTSOCK: return JN_BADSOCK;
    case ENOMEM: case EMFILE: case ENFILE: case ENOBUFS: return JN_NOMEM;
    case ETIMEDOUT: return JN_TIMEDOUT;
    case ENOTCONN: return JN_NOTCONN;
    default: return JN_ERR;
    }
}
static unsigned jn_ms(void) { struct timespec t; clock_gettime(CLOCK_MONOTONIC, &t); return (unsigned)(t.tv_sec * 1000u + t.tv_nsec / 1000000); }
static void jn_sleep(void) { struct timespec t; t.tv_sec = 0; t.tv_nsec = 1000000; nanosleep(&t, 0); }
static struct sockaddr_in jn_addr(int ip, int port)
{
    struct sockaddr_in a;
    memset(&a, 0, sizeof a);
    a.sin_family = AF_INET;
    a.sin_addr.s_addr = htonl((unsigned)ip);
    a.sin_port = htons((unsigned short)port);
    return a;
}
static int jb_socket(int kind)
{
    int s = socket(AF_INET, kind == 1 ? SOCK_STREAM : SOCK_DGRAM, 0), one = 1;
    if (s < 0) return jn_errno();
    fcntl(s, F_SETFL, fcntl(s, F_GETFL, 0) | O_NONBLOCK);
    setsockopt(s, SOL_SOCKET, SO_REUSEADDR, &one, sizeof one);
    return s;
}
static int jb_bind(int s, int ip, int port) { struct sockaddr_in a = jn_addr(ip, port); return bind(s, (struct sockaddr *)&a, sizeof a) < 0 ? jn_errno() : 0; }
static int jb_listen(int s, int n) { return listen(s, n) < 0 ? jn_errno() : 0; }
static int jb_accept(int s, int *ip, int *port)
{
    struct sockaddr_in a;
    socklen_t l = sizeof a;
    int c = accept(s, (struct sockaddr *)&a, &l);
    if (c < 0) return jn_errno();
    fcntl(c, F_SETFL, fcntl(c, F_GETFL, 0) | O_NONBLOCK);
    *ip = (int)ntohl(a.sin_addr.s_addr); *port = ntohs(a.sin_port);
    return c;
}
static int jb_connect(int s, int ip, int port)
{
    struct sockaddr_in a = jn_addr(ip, port);
    int r = connect(s, (struct sockaddr *)&a, sizeof a);
    if (r == 0) return 0;
    return errno == EINPROGRESS ? 0 : jn_errno();
}
static int jb_cstatus(int s)
{
    struct pollfd p;
    int err = 0;
    socklen_t l = sizeof err;
    p.fd = s; p.events = POLLOUT; p.revents = 0;
    if (poll(&p, 1, 0) <= 0) return JN_AGAIN;
    if (getsockopt(s, SOL_SOCKET, SO_ERROR, &err, &l) < 0) return jn_errno();
    if (err) { errno = err; return jn_errno(); }
    return 0;
}
static int jb_send(int s, const void *p, int n) { int r = (int)send(s, p, n, MSG_NOSIGNAL); return r < 0 ? jn_errno() : r; }
static int jb_recv(int s, void *p, int n) { int r = (int)recv(s, p, n, 0); return r < 0 ? jn_errno() : r; }
static int jb_sendto(int s, const void *p, int n, int ip, int port)
{
    struct sockaddr_in a = jn_addr(ip, port);
    int r = (int)sendto(s, p, n, MSG_NOSIGNAL, (struct sockaddr *)&a, sizeof a);
    return r < 0 ? jn_errno() : r;
}
static int jb_recvfrom(int s, void *p, int n, int *ip, int *port)
{
    struct sockaddr_in a;
    socklen_t l = sizeof a;
    int r = (int)recvfrom(s, p, n, 0, (struct sockaddr *)&a, &l);
    if (r < 0) return jn_errno();
    *ip = (int)ntohl(a.sin_addr.s_addr); *port = ntohs(a.sin_port);
    return r;
}
static int jb_avail(int s) { int n = 0; if (ioctl(s, FIONREAD, &n) < 0) return jn_errno(); return n; }
static int jb_shutdown(int s) { return shutdown(s, SHUT_WR) < 0 ? jn_errno() : 0; }
static int jb_close(int s) { return close(s) < 0 ? jn_errno() : 0; }
static int jb_info(int s, int *o)
{
    struct sockaddr_in a;
    socklen_t l = sizeof a;
    o[0] = o[1] = o[2] = o[3] = 0;
    if (getsockname(s, (struct sockaddr *)&a, &l) < 0) return jn_errno();
    o[0] = (int)ntohl(a.sin_addr.s_addr); o[1] = ntohs(a.sin_port);
    l = sizeof a;
    if (getpeername(s, (struct sockaddr *)&a, &l) == 0) { o[2] = (int)ntohl(a.sin_addr.s_addr); o[3] = ntohs(a.sin_port); }
    return 0;
}
static int jb_resolve(const char *host, int *ip)
{
    struct addrinfo h, *r = 0;
    memset(&h, 0, sizeof h);
    h.ai_family = AF_INET; h.ai_socktype = SOCK_STREAM;
    if (getaddrinfo(host, 0, &h, &r) != 0 || !r) return JN_NOHOST;
    *ip = (int)ntohl(((struct sockaddr_in *)r->ai_addr)->sin_addr.s_addr);
    freeaddrinfo(r);
    return 0;
}
static int jb_status(int *o) { o[0] = 1; o[1] = (int)0x7F000001; o[2] = 0; o[3] = 1; return 0; }
static int jb_config(int a, int b, int c) { (void)a; (void)b; (void)c; return 0; }
static int jb_ping(int ip, int seq) { (void)ip; (void)seq; return 0; }
#else
/* the device: one ioctl per operation */
extern int sys_net_call(void *call, int size);
extern int sys_ms(void);
extern void sys_delay(int ms);
typedef struct { int op, sock, result; unsigned a, b, c, d; int len; unsigned char data[1024]; } JNetCall;   /* NET_CALL */
static JNetCall jn_call;
static unsigned jn_ms(void) { return (unsigned)sys_ms(); }
static void jn_sleep(void) { sys_delay(10); }
static int jd(int op, int sock, unsigned a, unsigned b)
{
    jn_call.op = op; jn_call.sock = sock; jn_call.a = a; jn_call.b = b; jn_call.c = jn_call.d = 0; jn_call.result = 0;
    if (sys_net_call(&jn_call, sizeof jn_call) != 0) return JN_UNREACH;     /* no net.sys */
    return jn_call.result;
}
static int jb_socket(int kind) { return jd(1, 0, (unsigned)kind, 0); }
static int jb_bind(int s, int ip, int port) { return jd(2, s, (unsigned)ip, (unsigned)port); }
static int jb_listen(int s, int n) { return jd(3, s, (unsigned)n, 0); }
static int jb_accept(int s, int *ip, int *port)
{
    int r = jd(4, s, 0, 0);
    if (r >= 0) { *ip = (int)jn_call.a; *port = (int)jn_call.b; }
    return r;
}
static int jb_connect(int s, int ip, int port) { return jd(5, s, (unsigned)ip, (unsigned)port); }
static int jb_cstatus(int s) { return jd(6, s, 0, 0); }
static int jb_send(int s, const void *p, int n)
{
    if (n > 1024) n = 1024;
    memcpy(jn_call.data, p, n);
    jn_call.len = n;
    jn_call.op = 7; jn_call.sock = s; jn_call.result = 0;
    if (sys_net_call(&jn_call, sizeof jn_call) != 0) return JN_UNREACH;
    return jn_call.result;
}
static int jb_recv(int s, void *p, int n)
{
    int r;
    if (n > 1024) n = 1024;
    jn_call.len = n;
    jn_call.op = 8; jn_call.sock = s; jn_call.result = 0;
    if (sys_net_call(&jn_call, sizeof jn_call) != 0) return JN_UNREACH;
    r = jn_call.result;
    if (r > 0) memcpy(p, jn_call.data, r);
    return r;
}
static int jb_sendto(int s, const void *p, int n, int ip, int port)
{
    if (n > 512) return JN_INVAL;
    memcpy(jn_call.data, p, n);
    jn_call.len = n; jn_call.a = (unsigned)ip; jn_call.b = (unsigned)port;
    jn_call.op = 9; jn_call.sock = s; jn_call.result = 0;
    if (sys_net_call(&jn_call, sizeof jn_call) != 0) return JN_UNREACH;
    return jn_call.result;
}
static int jb_recvfrom(int s, void *p, int n, int *ip, int *port)
{
    int r;
    if (n > 512) n = 512;
    jn_call.len = n;
    jn_call.op = 10; jn_call.sock = s; jn_call.result = 0;
    if (sys_net_call(&jn_call, sizeof jn_call) != 0) return JN_UNREACH;
    r = jn_call.result;
    if (r >= 0) { memcpy(p, jn_call.data, r); *ip = (int)jn_call.a; *port = (int)jn_call.b; }
    return r;
}
static int jb_avail(int s) { return jd(11, s, 0, 0); }
static int jb_shutdown(int s) { return jd(12, s, 0, 0); }
static int jb_close(int s) { return jd(13, s, 0, 0); }
static int jb_info(int s, int *o)
{
    int r = jd(14, s, 0, 0);
    o[0] = o[1] = o[2] = o[3] = 0;
    if (r == 0) { o[0] = (int)jn_call.a; o[1] = (int)jn_call.b; o[2] = (int)jn_call.c; o[3] = (int)jn_call.d; }
    return r;
}
static int jb_resolve(const char *host, int *ip)
{
    int r;
    strncpy((char *)jn_call.data, host, 1023);
    jn_call.data[1023] = 0;
    jn_call.op = 15; jn_call.sock = 0; jn_call.result = 0;
    if (sys_net_call(&jn_call, sizeof jn_call) != 0) return JN_UNREACH;
    r = jn_call.result;
    if (r == 0) *ip = (int)jn_call.a;
    return r;
}
static int jb_status(int *o)
{
    int r = jd(16, 0, 0, 0);
    o[0] = (int)jn_call.a; o[1] = (int)jn_call.b; o[2] = (int)jn_call.c; o[3] = (int)jn_call.d;
    return r;
}
static int jb_config(int a, int b, int c)
{
    jn_call.c = (unsigned)c;
    jn_call.op = 17; jn_call.sock = 0; jn_call.a = (unsigned)a; jn_call.b = (unsigned)b; jn_call.result = 0;
    if (sys_net_call(&jn_call, sizeof jn_call) != 0) return JN_UNREACH;
    return jn_call.result;
}
static int jb_ping(int ip, int seq)
{
    int r = jd(18, 0, (unsigned)ip, (unsigned)seq);
    return r < 0 ? r : jn_call.len;
}
#endif

/* ---- blocking on top of the non-blocking back end; timeout 0 = wait forever ---- */
#define JN_WAIT(r, expr, tmo) do { unsigned t0_ = jn_ms(); for (;;) { (r) = (expr); if ((r) != JN_AGAIN) break; \
    if ((tmo) > 0 && jn_ms() - t0_ >= (unsigned)(tmo)) { (r) = JN_TIMEDOUT; break; } jn_sleep(); } } while (0)

static void n_net_socket(JVM *vm, int *a) { a[0] = jb_socket(a[0]); }
static void n_net_bind(JVM *vm, int *a) { a[0] = jb_bind(a[0], a[1], a[2]); }
static void n_net_listen(JVM *vm, int *a) { a[0] = jb_listen(a[0], a[1]); }
static void n_net_connect(JVM *vm, int *a)         /* (int s, int ip, int port, int timeoutMs) */
{
    int r = jb_connect(a[0], a[1], a[2]);
    if (r == 0) { int tmo = a[3]; JN_WAIT(r, jb_cstatus(a[0]), tmo); }
    a[0] = r;
}
static void n_net_accept(JVM *vm, int *a)          /* (int s, int timeoutMs, int[] peer) */
{
    int ip = 0, port = 0, r, tmo = a[1];
    Obj *o = OBJ(a[2]);
    JN_WAIT(r, jb_accept(a[0], &ip, &port), tmo);
    if (r >= 0 && o && o->len >= 2) { o->d[0] = ip; o->d[1] = port; }
    a[0] = r;
}
static int jn_range(JVM *vm, Obj *o, int off, int len)
{
    if (!o) { vm_throw(vm, "java/lang/NullPointerException", 0); return 0; }
    if (off < 0 || len < 0 || off + len > o->len) { vm_throw(vm, "java/lang/IndexOutOfBoundsException", 0); return 0; }
    return 1;
}
static void n_net_read(JVM *vm, int *a)            /* (int s, byte[] b, int off, int len, int timeoutMs) -> n, 0 = end of stream */
{
    Obj *o = OBJ(a[1]);
    int r, tmo = a[4];
    if (!jn_range(vm, o, a[2], a[3])) return;
    if (a[3] == 0) { a[0] = 0; return; }
    JN_WAIT(r, jb_recv(a[0], (char *)o->d + a[2], a[3]), tmo);
    a[0] = r;
}
static void n_net_write(JVM *vm, int *a)           /* (int s, byte[] b, int off, int len) -> len, writes it all */
{
    Obj *o = OBJ(a[1]);
    int done = 0, len = a[3], r = 0;
    if (!jn_range(vm, o, a[2], len)) return;
    while (done < len) {
        int tmo = 60000;
        JN_WAIT(r, jb_send(a[0], (char *)o->d + a[2] + done, len - done), tmo);
        if (r < 0) break;
        done += r;
    }
    a[0] = r < 0 ? r : len;
}
static void n_net_sendto(JVM *vm, int *a)          /* (int s, byte[] b, int off, int len, int ip, int port) */
{
    Obj *o = OBJ(a[1]);
    if (!jn_range(vm, o, a[2], a[3])) return;
    a[0] = jb_sendto(a[0], (char *)o->d + a[2], a[3], a[4], a[5]);
}
static void n_net_recvfrom(JVM *vm, int *a)        /* (int s, byte[] b, int off, int len, int timeoutMs, int[] from) */
{
    Obj *o = OBJ(a[1]), *f = OBJ(a[5]);
    int r, ip = 0, port = 0, tmo = a[4];
    if (!jn_range(vm, o, a[2], a[3])) return;
    JN_WAIT(r, jb_recvfrom(a[0], (char *)o->d + a[2], a[3], &ip, &port), tmo);
    if (r >= 0 && f && f->len >= 2) { f->d[0] = ip; f->d[1] = port; }
    a[0] = r;
}
static void n_net_available(JVM *vm, int *a) { a[0] = jb_avail(a[0]); }
static void n_net_shutdown(JVM *vm, int *a) { a[0] = jb_shutdown(a[0]); }
static void n_net_close(JVM *vm, int *a) { a[0] = jb_close(a[0]); }
static void n_net_info(JVM *vm, int *a)            /* (int s, int[4] out): local ip, port, peer ip, port */
{
    Obj *o = OBJ(a[1]);
    int v[4], r = jb_info(a[0], v);
    if (r == 0 && o && o->len >= 4) { o->d[0] = v[0]; o->d[1] = v[1]; o->d[2] = v[2]; o->d[3] = v[3]; }
    a[0] = r;
}
static void n_net_resolve(JVM *vm, int *a)         /* (String host, int timeoutMs, int[] ip) */
{
    char *h = jstr(vm, a[0]);
    Obj *o = OBJ(a[2]);
    int r, ip = 0, tmo = a[1];
    JN_WAIT(r, jb_resolve(h, &ip), tmo);
    free(h);
    if (r == 0 && o && o->len >= 1) o->d[0] = ip;
    a[0] = r;
}
static void n_net_status(JVM *vm, int *a)          /* (int[4] out): link up, our ip, dns, link device present */
{
    Obj *o = OBJ(a[0]);
    int v[4], r = jb_status(v);
    if (r == 0 && o && o->len >= 4) { o->d[0] = v[0]; o->d[1] = v[1]; o->d[2] = v[2]; o->d[3] = v[3]; }
    a[0] = r;
}
static void n_net_config(JVM *vm, int *a) { a[0] = jb_config(a[0], a[1], a[2]); }
static void n_net_ping(JVM *vm, int *a) { a[0] = jb_ping(a[0], a[1]); }
static void n_net_millis(JVM *vm, int *a) { a[0] = (int)jn_ms(); }

typedef struct { const char *n; NativeFn f; } NetEnt;
static NativeFn lookup_net(const char *name)
{
    static const NetEnt t[] = {
        { "socket", n_net_socket }, { "bind", n_net_bind }, { "listen", n_net_listen }, { "connect", n_net_connect },
        { "accept", n_net_accept }, { "read", n_net_read }, { "write", n_net_write }, { "sendto", n_net_sendto },
        { "recvfrom", n_net_recvfrom }, { "available", n_net_available }, { "shutdown", n_net_shutdown },
        { "close", n_net_close }, { "info", n_net_info }, { "resolve", n_net_resolve }, { "status", n_net_status },
        { "config", n_net_config }, { "ping", n_net_ping }, { "millis", n_net_millis }, { 0, 0 } };
    int i;
    for (i = 0; t[i].n; i++) if (!strcmp(t[i].n, name)) return t[i].f;
    return 0;
}
