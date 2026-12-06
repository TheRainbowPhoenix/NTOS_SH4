/* netstack: a small TCP/IP stack for a point-to-point PPP link (serial or USB CDC-ACM).
 * Portable C with no operating-system calls, so the kernel driver (drivers/net.c) and the host test
 * (tests/net_test.c) use the same code. Everything is non-blocking and driven by ns_poll():
 *   PPP (HDLC framing, LCP, IPCP with address and DNS assignment), IPv4 without fragments, ICMP echo,
 *   UDP, TCP (client and server, go-back-N retransmit), a DNS A-record resolver, and loopback.
 * Addresses are host-order u32 (10.0.0.2 = 0x0A000002), ports host-order u16. */
#pragma once
#include <stddef.h>

typedef unsigned char u8;
typedef unsigned short u16;
typedef unsigned int u32;

enum { NS_TCP = 1, NS_UDP = 2 };
/* results: >= 0 is a value; negative is NS_AGAIN (try again later) or an error */
enum {
    NS_AGAIN = -1, NS_ERR = -2, NS_REFUSED = -3, NS_UNREACH = -4, NS_INUSE = -5, NS_RESET = -6,
    NS_BADSOCK = -7, NS_NOMEM = -8, NS_TIMEDOUT = -9, NS_NOHOST = -10, NS_NOTCONN = -11, NS_INVAL = -12
};
#define NS_SOCKS 10
#define NS_BUF 2048          /* TCP buffer per direction */
#define NS_MSS 512
#define NS_DGRAMS 4          /* queued datagrams per UDP socket */
#define NS_DGMAX 512
#define NS_DNS_CACHE 8
#define NS_LOOPBACK 0x7F000001u

typedef struct {
    void (*put)(void *ctx, const u8 *p, int n);   /* send bytes on the line */
    int (*get)(void *ctx);                        /* one received byte, -1 if none */
    void *ctx;
} NS_LINK;

typedef struct { u32 ip; u16 port, len; u8 d[NS_DGMAX]; } NS_DGRAM;

typedef struct {
    u8 kind, state, flags, listener;     /* listener: socket this one was accepted from + 1 */
    u32 lip, rip;
    u16 lport, rport;
    int err;
    /* TCP */
    u32 iss, snd_una, snd_nxt, rcv_nxt, snd_wnd;
    u32 last_tx, rto;
    u8 retries, backlog, acc_n, acc[4];
    u16 txlen, rxlen;
    union {
        struct { u8 tx[NS_BUF], rx[NS_BUF]; } t;
        struct { NS_DGRAM q[NS_DGRAMS]; u8 head, count; } u;
    } b;
} NS_SOCK;

typedef struct {
    char name[48];
    u32 ip, sent;
    u8 state, tries;                     /* 0 free, 1 asking, 2 known, 3 failed */
} NS_DNS;

typedef struct { u16 len; u8 d[NS_MSS + 64]; } NS_LOOP;
#define NS_LOOPS 8

typedef struct NS {
    NS_LINK link;
    u32 now, seed;
    /* PPP */
    u8 in_frame, esc, cl;
    u16 flen;
    u8 frame[1600];
    u8 lcp_id, ipcp_id, lcp_open, ipcp_open, lcp_req_ok, lcp_peer_ok, ipcp_req_ok, ipcp_peer_ok;
    u8 up_flag, want_dns;
    u32 lcp_sent, ipcp_sent, magic, peer_magic, echo_at;
    u32 local_ip, peer_ip, dns, cfg_local, cfg_peer;
    u16 ip_id;
    /* sockets */
    NS_SOCK s[NS_SOCKS];
    u16 next_port;
    NS_DNS dns_cache[NS_DNS_CACHE];
    u16 dns_port, dns_qid;
    u8 lo_head, lo_count;
    NS_LOOP lo[NS_LOOPS];
    u8 pkt[NS_MSS + 96];
    u32 rx_packets, tx_packets, rx_bad, ping_rx;
} NS;

typedef struct { u32 lip, rip; u16 lport, rport; u8 kind, state; } NS_SOCKINFO;

void ns_init(NS *n, const NS_LINK *link, u32 seed);
/* local/peer: the addresses to use; 0 = take what the peer assigns. A side that has `peer` set assigns it. */
void ns_configure(NS *n, u32 local, u32 peer, u32 dns);
void ns_poll(NS *n, u32 now_ms);
int ns_is_up(const NS *n);
u32 ns_local_ip(const NS *n);
u32 ns_dns_server(const NS *n);

int ns_socket(NS *n, int kind);
int ns_bind(NS *n, int s, u32 ip, u16 port);
int ns_listen(NS *n, int s, int backlog);
int ns_accept(NS *n, int s, u32 *rip, u16 *rport);
int ns_connect(NS *n, int s, u32 ip, u16 port);     /* TCP: starts the handshake; UDP: sets the default peer */
int ns_connect_status(NS *n, int s);                /* 0 connected, NS_AGAIN, or an error */
int ns_send(NS *n, int s, const void *p, int len);
int ns_recv(NS *n, int s, void *p, int len);        /* 0: the peer closed */
int ns_sendto(NS *n, int s, const void *p, int len, u32 ip, u16 port);
int ns_recvfrom(NS *n, int s, void *p, int len, u32 *ip, u16 *port);
int ns_available(NS *n, int s);
int ns_shutdown(NS *n, int s);                      /* no more sending (FIN) */
int ns_close(NS *n, int s);
int ns_info(NS *n, int s, NS_SOCKINFO *i);
int ns_resolve(NS *n, const char *name, u32 *ip);   /* NS_AGAIN while the query is out */
int ns_ping(NS *n, u32 dst, u16 seq);                 /* sends one echo request; replies are counted in ping_rx */
