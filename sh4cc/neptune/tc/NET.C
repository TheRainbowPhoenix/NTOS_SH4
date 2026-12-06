/* NET: look at and use the network driver (net.sys) from the command line.
 *   net                      link state and addresses
 *   net config IP PEER DNS   addresses to use on the PPP link (0 = take what the other end assigns)
 *   net resolve HOST         DNS lookup
 *   net ping HOST [COUNT]    ICMP echo
 *   net get HOST[:PORT]/PATH HTTP GET, the reply is printed
 * Needs the PPP partner (a PC running pppd, or a Windows direct cable connection) for anything but 127.x. */
#include <stdio.h>
#include <string.h>
#include <stdlib.h>

extern int sys_net_call(void *call, int size);
extern int sys_ms(void);
extern void sys_delay(int ms);

typedef struct { int op, sock, result; unsigned a, b, c, d; int len; unsigned char data[1024]; } NetCall;
static NetCall nc;

static int call(int op, int sock, unsigned a, unsigned b)
{
    nc.op = op; nc.sock = sock; nc.a = a; nc.b = b; nc.result = 0;
    if (sys_net_call(&nc, sizeof nc) != 0) { printf("net: the network driver is not loaded\n"); exit(2); }
    return nc.result;
}
static unsigned parse_ip(char *s)
{
    unsigned v = 0, part = 0, parts = 0, i;
    for (i = 0; ; i++) {
        if (s[i] == '.' || s[i] == 0) {
            if (part > 255) return 0xFFFFFFFF;
            v = v << 8 | part; part = 0; parts++;
            if (!s[i]) break;
        } else if (s[i] >= '0' && s[i] <= '9') part = part * 10 + s[i] - '0';
        else return 0xFFFFFFFF;
    }
    return parts == 4 ? v : 0xFFFFFFFF;
}
static void show_ip(unsigned v) { printf("%u.%u.%u.%u", v >> 24, (v >> 16) & 255, (v >> 8) & 255, v & 255); }
static int resolve(char *host, unsigned *ip)
{
    int t0 = sys_ms(), r;
    unsigned lit = parse_ip(host);
    if (lit != 0xFFFFFFFF) { *ip = lit; return 0; }
    for (;;) {
        strncpy((char *)nc.data, host, 1023);
        r = call(15, 0, 0, 0);
        if (r != -1) break;
        if (sys_ms() - t0 > 10000) { r = -9; break; }
        sys_delay(20);
    }
    if (r == 0) *ip = nc.a;
    return r;
}
static void status(void)
{
    call(16, 0, 0, 0);
    printf("link device : %s\n", nc.d ? "present" : "none (loopback only)");
    printf("PPP link    : %s\n", nc.a ? "up" : "down");
    printf("address     : "); show_ip(nc.b); printf("\n");
    printf("dns server  : "); show_ip(nc.c); printf("\n");
}
static int get(char *url)
{
    char host[80], req[300], *p, *slash;
    unsigned ip, port = 80;
    int s, r, t0, total = 0, i;
    if (!strncmp(url, "http://", 7)) url += 7;
    slash = strchr(url, '/');
    i = slash ? (int)(slash - url) : (int)strlen(url);
    if (i > 70) i = 70;
    memcpy(host, url, i); host[i] = 0;
    p = strchr(host, ':');
    if (p) { *p = 0; port = (unsigned)atoi(p + 1); }
    r = resolve(host, &ip);
    if (r) { printf("net: cannot resolve %s (%d)\n", host, r); return 1; }
    s = call(1, 0, 1, 0);
    if (s < 0) { printf("net: no socket (%d)\n", s); return 1; }
    call(5, s, ip, port);
    t0 = sys_ms();
    while ((r = call(6, s, 0, 0)) == -1) { if (sys_ms() - t0 > 20000) { r = -9; break; } sys_delay(20); }
    if (r) { printf("net: connect failed (%d)\n", r); call(13, s, 0, 0); return 1; }
    sprintf(req, "GET %s HTTP/1.0\r\nHost: %s\r\nUser-Agent: Neptune-net\r\n\r\n", slash ? slash : "/", host);
    nc.len = (int)strlen(req); memcpy(nc.data, req, nc.len);
    nc.op = 7; nc.sock = s; nc.result = 0;
    sys_net_call(&nc, sizeof nc);
    t0 = sys_ms();
    for (;;) {
        nc.len = 512; nc.op = 8; nc.sock = s; nc.result = 0;
        sys_net_call(&nc, sizeof nc);
        r = nc.result;
        if (r == -1) { if (sys_ms() - t0 > 20000) break; sys_delay(20); continue; }
        if (r <= 0) break;
        t0 = sys_ms();
        fwrite(nc.data, 1, r, stdout);
        total += r;
    }
    printf("\n[%d bytes]\n", total);
    call(13, s, 0, 0);
    return 0;
}
int main(int argc, char **argv)
{
    unsigned ip, a, b, c;
    int i, count, got, before, t0;
    if (argc < 2 || !strcmp(argv[1], "status")) { status(); return 0; }
    if (!strcmp(argv[1], "config") && argc >= 5) {
        a = parse_ip(argv[2]); b = parse_ip(argv[3]); c = parse_ip(argv[4]);
        if (!strcmp(argv[2], "0")) a = 0;
        if (!strcmp(argv[3], "0")) b = 0;
        if (!strcmp(argv[4], "0")) c = 0;
        if (a == 0xFFFFFFFF || b == 0xFFFFFFFF || c == 0xFFFFFFFF) { printf("net: bad address\n"); return 1; }
        nc.c = c;
        nc.op = 17; nc.sock = 0; nc.a = a; nc.b = b; nc.result = 0;
        sys_net_call(&nc, sizeof nc);
        status();
        return 0;
    }
    if (!strcmp(argv[1], "resolve") && argc >= 3) {
        i = resolve(argv[2], &ip);
        if (i) { printf("net: %s: %s\n", argv[2], i == -10 ? "unknown host" : i == -4 ? "network unreachable (no link or DNS server)" : "no answer"); return 1; }
        printf("%s = ", argv[2]); show_ip(ip); printf("\n");
        return 0;
    }
    if (!strcmp(argv[1], "ping") && argc >= 3) {
        count = argc >= 4 ? atoi(argv[3]) : 4;
        i = resolve(argv[2], &ip);
        if (i) { printf("net: cannot resolve %s\n", argv[2]); return 1; }
        before = call(18, 0, ip, 0);
        got = 0;
        for (i = 1; i <= count; i++) {
            int base = nc.len;
            before = call(18, 0, ip, i);
            if (before < 0) { printf("net: network unreachable\n"); return 1; }
            t0 = sys_ms();
            while (sys_ms() - t0 < 2000) {
                sys_delay(10);
                call(18, 0, ip, i);
                if (nc.len > base) break;
            }
            if (nc.len > base) { got++; printf("reply from "); show_ip(ip); printf(": seq=%d time=%dms\n", i, sys_ms() - t0); }
            else printf("request %d timed out\n", i);
        }
        printf("%d of %d answered\n", got, count);
        return got ? 0 : 1;
    }
    if (!strcmp(argv[1], "get") && argc >= 3) return get(argv[2]);
    printf("usage: net [status | config IP PEER DNS | resolve HOST | ping HOST [N] | get HOST[:PORT]/PATH]\n");
    return 1;
}
