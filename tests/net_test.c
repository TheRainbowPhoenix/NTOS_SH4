/* Host test of drivers/net/netstack.c: two stacks joined by a simulated PPP line (with optional byte
 * corruption), a Windows-style CLIENT handshake, address assignment, ping, UDP, DNS, loopback, and TCP
 * transfers in both directions with orderly close, refusal and a lossy line. make test */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "../drivers/net/netstack.c"

#define CHECK(c) do { if (!(c)) { printf("FAIL line %d: %s\n", __LINE__, #c); exit(1); } } while (0)

typedef struct { u8 q[1 << 16]; unsigned h, t; } FIFO;
static FIFO ab, ba;                     /* a->b, b->a */
static unsigned noise;                  /* per-mille bytes corrupted */
static unsigned rng = 12345;
static unsigned rnd16(void) { rng = rng * 1103515245u + 12345u; return (rng >> 8) & 0xFFFF; }
typedef struct { FIFO *tx, *rx; } END;
static void put(void *c, const u8 *p, int n)
{
    FIFO *f = ((END *)c)->tx;
    for (int i = 0; i < n; i++) {
        u8 b = p[i];
        if (noise && rnd16() % 1000 < noise) b ^= 0x10;
        f->q[f->t++ & 0xFFFF] = b;
    }
}
static int get_(void *c)
{
    FIFO *f = ((END *)c)->rx;
    return f->h == f->t ? -1 : f->q[f->h++ & 0xFFFF];
}
static END ea = { &ab, &ba }, eb = { &ba, &ab };
static NS A, B;
static u32 now;
static void step(int ms) { while (ms--) { now++; ns_poll(&A, now); ns_poll(&B, now); } }
#define IP(a, b, c, d) ((u32)(a) << 24 | (b) << 16 | (c) << 8 | (d))

static int wait_up(int ms) { while (ms-- > 0) { step(1); if (ns_is_up(&A) && ns_is_up(&B)) return 1; } return 0; }

static unsigned char pat(int i) { return (unsigned char)(i * 7 + (i >> 8)); }

/* push `len` bytes of pattern from a to b through TCP, b echoes bytes incremented by 1, a checks */
static int transfer(NS *na, int sa, NS *nb, int sb, int len, int limit_ms)
{
    int sent = 0, got = 0, back = 0, echoed = 0;
    unsigned char buf[700], out[700];
    for (int t = 0; t < limit_ms && back < len; t++) {
        step(1);
        if (sent < len) {
            int k = len - sent > 600 ? 600 : len - sent;
            for (int i = 0; i < k; i++) buf[i] = pat(sent + i);
            int r = ns_send(na, sa, buf, k);
            if (r > 0) sent += r;
            else if (r != NS_AGAIN) { printf("send error %d\n", r); return 0; }
        }
        int r = ns_recv(nb, sb, out, sizeof out);
        if (r > 0) {
            for (int i = 0; i < r; i++) { if (out[i] != pat(got + i)) { printf("data mismatch at %d\n", got + i); return 0; } out[i]++; }
            got += r;
            int w = 0;
            while (w < r) { int x = ns_send(nb, sb, out + w, r - w); if (x > 0) w += x; else { step(1); } }
            echoed += r;
        }
        r = ns_recv(na, sa, out, sizeof out);
        if (r > 0) {
            for (int i = 0; i < r; i++) if (out[i] != (unsigned char)(pat(back + i) + 1)) { printf("echo mismatch at %d\n", back + i); return 0; }
            back += r;
        }
    }
    return back == len && got == len && echoed == len;
}

static void dns_server(int s, const char *name, u32 ip)
{
    u8 q[300], a[340];
    u32 from; u16 port;
    int n = ns_recvfrom(&B, s, q, sizeof q, &from, &port);
    if (n <= 0) return;
    (void)name;
    memcpy(a, q, n);
    a[2] = 0x81; a[3] = 0x80; a[7] = 1;
    int k = n;
    a[k++] = 0xC0; a[k++] = 12; a[k++] = 0; a[k++] = 1; a[k++] = 0; a[k++] = 1;
    a[k++] = 0; a[k++] = 0; a[k++] = 1; a[k++] = 0; a[k++] = 0; a[k++] = 4;
    a[k++] = ip >> 24; a[k++] = ip >> 16; a[k++] = ip >> 8; a[k++] = (u8)ip;
    ns_sendto(&B, s, a, k, from, port);
}

int main(void)
{
    NS_LINK la = { put, get_, &ea }, lb = { put, get_, &eb };
    ns_init(&A, &la, 1);
    ns_init(&B, &lb, 2);
    ns_configure(&B, IP(10, 0, 0, 1), IP(10, 0, 0, 2), IP(10, 0, 0, 1));

    /* a Windows-style partner first announces itself on the raw line */
    static const char hello[] = "CLIENT";
    for (int i = 0; i < 6; i++) { ba.q[ba.t++ & 0xFFFF] = (u8)hello[i]; }
    ns_poll(&A, 1);
    char got[16] = { 0 };
    for (int i = 0; i < 12; i++) { int c = get_(&(END){ &ba, &ab }); got[i] = (char)c; }
    CHECK(!strcmp(got, "CLIENTSERVER"));
    ab.h = ab.t = ba.h = ba.t = 0;

    /* 1: link and address assignment */
    CHECK(wait_up(20000));
    CHECK(ns_local_ip(&A) == IP(10, 0, 0, 2));
    CHECK(ns_dns_server(&A) == IP(10, 0, 0, 1));
    printf("ok   PPP up: A=%u.%u.%u.%u\n", A.local_ip >> 24, (A.local_ip >> 16) & 255, (A.local_ip >> 8) & 255, A.local_ip & 255);

    /* 2: ping */
    CHECK(ns_ping(&A, IP(10, 0, 0, 1), 1) >= 0);
    step(100);
    CHECK(A.ping_rx == 1);
    CHECK(ns_ping(&B, IP(10, 0, 0, 2), 1) >= 0);
    step(100);
    CHECK(B.ping_rx == 1);
    printf("ok   ping both ways\n");

    /* 3: UDP */
    int ub = ns_socket(&B, NS_UDP), ua = ns_socket(&A, NS_UDP);
    CHECK(ns_bind(&B, ub, 0, 7000) == 0);
    CHECK(ns_sendto(&A, ua, "hello", 5, IP(10, 0, 0, 1), 7000) == 5);
    step(50);
    char buf[64]; u32 fip; u16 fport;
    int n = ns_recvfrom(&B, ub, buf, sizeof buf, &fip, &fport);
    CHECK(n == 5 && !memcmp(buf, "hello", 5) && fip == IP(10, 0, 0, 2));
    CHECK(ns_sendto(&B, ub, "world!", 6, fip, fport) == 6);
    step(50);
    n = ns_recvfrom(&A, ua, buf, sizeof buf, &fip, &fport);
    CHECK(n == 6 && !memcmp(buf, "world!", 6) && fip == IP(10, 0, 0, 1) && fport == 7000);
    CHECK(ns_recvfrom(&A, ua, buf, sizeof buf, 0, 0) == NS_AGAIN);
    ns_close(&B, ub); ns_close(&A, ua);
    printf("ok   UDP\n");

    /* 4: DNS */
    int d53 = ns_socket(&B, NS_UDP);
    CHECK(ns_bind(&B, d53, 0, 53) == 0);
    u32 ip = 0;
    int r = NS_AGAIN;
    for (int t = 0; t < 3000 && r == NS_AGAIN; t++) {
        r = ns_resolve(&A, "Example.com", &ip);
        step(1);
        dns_server(d53, "example.com", IP(93, 184, 216, 34));
    }
    CHECK(r == 0 && ip == IP(93, 184, 216, 34));
    CHECK(ns_resolve(&A, "example.COM", &ip) == 0);                   /* cached */
    CHECK(ns_resolve(&A, "10.1.2.3", &ip) == 0 && ip == IP(10, 1, 2, 3));
    CHECK(ns_resolve(&A, "localhost", &ip) == 0 && ip == NS_LOOPBACK);
    ns_close(&B, d53);
    printf("ok   DNS\n");

    /* 5: TCP: connect, transfer 20000 bytes each way, close */
    int ls = ns_socket(&B, NS_TCP);
    CHECK(ns_bind(&B, ls, 0, 8080) == 0 && ns_listen(&B, ls, 2) == 0);
    int ca = ns_socket(&A, NS_TCP);
    CHECK(ns_connect(&A, ca, IP(10, 0, 0, 1), 8080) == 0);
    int cb = NS_AGAIN;
    u32 rip; u16 rport;
    for (int t = 0; t < 3000 && cb < 0; t++) { step(1); cb = ns_accept(&B, ls, &rip, &rport); }
    CHECK(cb >= 0 && rip == IP(10, 0, 0, 2));
    CHECK(ns_connect_status(&A, ca) == 0);
    CHECK(transfer(&A, ca, &B, cb, 20000, 60000));
    printf("ok   TCP 20000 bytes echoed\n");
    CHECK(ns_close(&A, ca) == 0);
    for (int t = 0; t < 3000; t++) { step(1); if (ns_recv(&B, cb, buf, sizeof buf) == 0) break; }
    CHECK(ns_recv(&B, cb, buf, sizeof buf) == 0);                      /* EOF */
    CHECK(ns_close(&B, cb) == 0);
    step(70000);
    int used = 0;
    for (int i = 0; i < NS_SOCKS; i++) used += A.s[i].kind != 0;
    CHECK(used == 0);
    printf("ok   TCP close, A has no sockets left\n");

    /* 6: refused */
    int cr = ns_socket(&A, NS_TCP);
    CHECK(ns_connect(&A, cr, IP(10, 0, 0, 1), 9) == 0);
    r = NS_AGAIN;
    for (int t = 0; t < 3000 && r == NS_AGAIN; t++) { step(1); r = ns_connect_status(&A, cr); }
    CHECK(r == NS_REFUSED);
    ns_close(&A, cr);
    printf("ok   connection refused\n");

    /* 7: loopback inside A, no line needed */
    int l1 = ns_socket(&A, NS_TCP);
    CHECK(ns_bind(&A, l1, 0, 5555) == 0 && ns_listen(&A, l1, 1) == 0);
    int c1 = ns_socket(&A, NS_TCP);
    CHECK(ns_connect(&A, c1, NS_LOOPBACK, 5555) == 0);
    int s1 = NS_AGAIN;
    for (int t = 0; t < 100 && s1 < 0; t++) { step(1); s1 = ns_accept(&A, l1, 0, 0); }
    CHECK(s1 >= 0 && ns_connect_status(&A, c1) == 0);
    CHECK(transfer(&A, c1, &A, s1, 5000, 20000));
    ns_close(&A, c1); ns_close(&A, s1); ns_close(&A, l1);
    printf("ok   loopback TCP\n");

    /* 8: a lossy line: 0.1% of bytes corrupted (about 40% of the big frames lost) */
    noise = 1;
    int cc = ns_socket(&A, NS_TCP);
    CHECK(ns_connect(&A, cc, IP(10, 0, 0, 1), 8080) == 0);
    int cd = NS_AGAIN;
    for (int t = 0; t < 60000 && cd < 0; t++) { step(1); cd = ns_accept(&B, ls, 0, 0); }
    CHECK(cd >= 0);
    CHECK(transfer(&A, cc, &B, cd, 6000, 600000));
    noise = 0;
    ns_close(&A, cc); ns_close(&B, cd);
    printf("ok   TCP over a lossy line (retransmits)\n");
    printf("net tests passed (rx_bad=%u)\n", A.rx_bad + B.rx_bad);
    return 0;
}
