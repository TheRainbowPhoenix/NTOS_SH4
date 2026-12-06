/* netstack: see netstack.h. No dependencies beyond the compiler's own headers. */
#include "netstack.h"

static void cpy(void *d, const void *s, int n) { u8 *a = d; const u8 *b = s; while (n-- > 0) *a++ = *b++; }
static void mov(void *d, const void *s, int n)
{
    u8 *a = d; const u8 *b = s;
    if (a < b) while (n-- > 0) *a++ = *b++;
    else { a += n; b += n; while (n-- > 0) *--a = *--b; }
}
static void zero(void *d, int n) { u8 *a = d; while (n-- > 0) *a++ = 0; }
static int slen(const char *s) { int n = 0; while (s[n]) n++; return n; }
static u16 rd16(const u8 *p) { return (u16)(p[0] << 8 | p[1]); }
static u32 rd32(const u8 *p) { return (u32)p[0] << 24 | (u32)p[1] << 16 | (u32)p[2] << 8 | p[3]; }
static void wr16(u8 *p, u32 v) { p[0] = (u8)(v >> 8); p[1] = (u8)v; }
static void wr32(u8 *p, u32 v) { p[0] = (u8)(v >> 24); p[1] = (u8)(v >> 16); p[2] = (u8)(v >> 8); p[3] = (u8)v; }
static u32 rnd(NS *n) { n->seed = n->seed * 1664525u + 1013904223u; return n->seed >> 4 ^ n->seed; }
#define SEQ_LT(a, b) ((int)((a) - (b)) < 0)
#define MIN(a, b) ((a) < (b) ? (a) : (b))

/* ---------------------------------------------------------------- checksums */
static u32 csum_add(u32 sum, const u8 *p, int n)
{
    for (; n > 1; n -= 2, p += 2) sum += (u32)(p[0] << 8 | p[1]);
    if (n) sum += (u32)p[0] << 8;
    return sum;
}
static u16 csum_end(u32 sum)
{
    while (sum >> 16) sum = (sum & 0xFFFF) + (sum >> 16);
    return (u16)~sum;
}
static u32 pseudo(u32 src, u32 dst, u8 proto, int len)
{
    return (src >> 16) + (src & 0xFFFF) + (dst >> 16) + (dst & 0xFFFF) + proto + (u32)len;
}

/* --------------------------------------------------------------------- HDLC */
static u16 fcs_tab[256];
static int fcs_ready;
static u16 fcs16(u16 fcs, const u8 *p, int n)
{
    if (!fcs_ready) {
        for (int i = 0; i < 256; i++) {
            u16 v = (u16)i;
            for (int b = 0; b < 8; b++) v = (v & 1) ? (u16)((v >> 1) ^ 0x8408) : (u16)(v >> 1);
            fcs_tab[i] = v;
        }
        fcs_ready = 1;
    }
    while (n--) fcs = (u16)((fcs >> 8) ^ fcs_tab[(fcs ^ *p++) & 0xFF]);
    return fcs;
}
typedef struct { NS *n; u8 buf[96]; int k; u16 fcs; } TX;
static void tx_flush(TX *t) { if (t->k) { t->n->link.put(t->n->link.ctx, t->buf, t->k); t->k = 0; } }
static void tx_raw(TX *t, u8 c) { if (t->k == (int)sizeof t->buf) tx_flush(t); t->buf[t->k++] = c; }
static void tx_byte(TX *t, u8 c)
{
    if (c < 0x20 || c == 0x7D || c == 0x7E) { tx_raw(t, 0x7D); tx_raw(t, c ^ 0x20); }
    else tx_raw(t, c);
}
static void ppp_send(NS *n, u16 proto, const u8 *p, int len)
{
    TX t = { n, {0}, 0, 0xFFFF };
    u8 head[4] = { 0xFF, 0x03, (u8)(proto >> 8), (u8)proto };
    if (!n->link.put) return;
    tx_raw(&t, 0x7E);
    for (int i = 0; i < 4; i++) tx_byte(&t, head[i]);
    for (int i = 0; i < len; i++) tx_byte(&t, p[i]);
    t.fcs = fcs16(0xFFFF, head, 4);
    t.fcs = fcs16(t.fcs, p, len);
    t.fcs ^= 0xFFFF;
    tx_byte(&t, (u8)t.fcs); tx_byte(&t, (u8)(t.fcs >> 8));
    tx_raw(&t, 0x7E);
    tx_flush(&t);
}

/* ------------------------------------------------------------------ LCP/IPCP */
enum { CP_REQ = 1, CP_ACK, CP_NAK, CP_REJ, CP_TERM, CP_TERMACK, CP_CODEREJ, CP_PROTOREJ, CP_ECHO, CP_ECHOREP };
#define PPP_LCP 0xC021
#define PPP_IPCP 0x8021
#define PPP_IP 0x0021

static void cp_send(NS *n, u16 proto, u8 code, u8 id, const u8 *o, int len)
{
    u8 b[96];
    if (len > 90) len = 90;
    b[0] = code; b[1] = id; wr16(b + 2, 4 + len);
    cpy(b + 4, o, len);
    ppp_send(n, proto, b, 4 + len);
}
static void lcp_request(NS *n)
{
    u8 o[6] = { 5, 6 };
    wr32(o + 2, n->magic);
    n->lcp_id++;
    n->lcp_sent = n->now ? n->now : 1;
    cp_send(n, PPP_LCP, CP_REQ, n->lcp_id, o, 6);
}
static void ipcp_request(NS *n)
{
    u8 o[12];
    int k = 0;
    o[k++] = 3; o[k++] = 6; wr32(o + k, n->local_ip); k += 4;
    if (n->want_dns) { o[k++] = 0x81; o[k++] = 6; wr32(o + k, n->dns); k += 4; }
    n->ipcp_id++;
    n->ipcp_sent = n->now ? n->now : 1;
    cp_send(n, PPP_IPCP, CP_REQ, n->ipcp_id, o, k);
}
static void link_down(NS *n)
{
    n->lcp_open = n->ipcp_open = n->lcp_req_ok = n->lcp_peer_ok = n->ipcp_req_ok = n->ipcp_peer_ok = 0;
    n->up_flag = 0;
    n->lcp_sent = n->ipcp_sent = 0;
}
static void lcp_check(NS *n)
{
    if (n->lcp_req_ok && n->lcp_peer_ok && !n->lcp_open) {
        n->lcp_open = 1;
        n->ipcp_req_ok = n->ipcp_peer_ok = 0;
        ipcp_request(n);
    }
}
static void ipcp_check(NS *n)
{
    if (n->ipcp_req_ok && n->ipcp_peer_ok && !n->ipcp_open) { n->ipcp_open = 1; n->up_flag = 1; }
}
/* Look at the peer's options. out[] collects, per kind, what to answer; returns the code to answer with. */
static int lcp_options(NS *n, const u8 *o, int len, u8 *out)
{
    u8 rej[64], nak[64];
    int nr = 0, nk = 0;
    while (len >= 2) {
        int t = o[0], l = o[1];
        if (l < 2 || l > len) break;
        int ok = 0;
        if (t == 1 || t == 2 || t == 7 || t == 8) ok = 1;
        else if (t == 5 && l == 6) {
            n->peer_magic = rd32(o + 2);
            if (n->peer_magic == n->magic) { /* looped back: pick a new number and have the peer do likewise */
                n->magic = rnd(n);
                if (nk + 6 <= 64) { nak[nk++] = 5; nak[nk++] = 6; wr32(nak + nk, rnd(n)); nk += 4; }
            }
            ok = 1;
        }
        if (!ok && nr + l <= 64) { cpy(rej + nr, o, l); nr += l; }
        o += l; len -= l;
    }
    if (nr) { cpy(out, rej, nr); return nr << 8 | CP_REJ; }
    if (nk) { cpy(out, nak, nk); return nk << 8 | CP_NAK; }
    return CP_ACK;
}
static void lcp_in(NS *n, const u8 *d, int len)
{
    if (len < 4) return;
    int code = d[0], id = d[1], pl = rd16(d + 2);
    if (pl > len || pl < 4) return;
    const u8 *o = d + 4;
    int ol = pl - 4;
    u8 out[64];
    switch (code) {
    case CP_REQ: {
        int r = lcp_options(n, o, ol, out);
        int c = r & 0xFF, k = r >> 8;
        if (n->lcp_open) { n->lcp_open = n->ipcp_open = n->up_flag = 0; n->lcp_req_ok = 0; lcp_request(n); }
        if (c == CP_ACK) { cp_send(n, PPP_LCP, CP_ACK, (u8)id, o, ol); n->lcp_peer_ok = 1; }
        else { cp_send(n, PPP_LCP, (u8)c, (u8)id, out, k); n->lcp_peer_ok = 0; }
        lcp_check(n);
        break;
    }
    case CP_ACK: if (id == n->lcp_id) { n->lcp_req_ok = 1; lcp_check(n); } break;
    case CP_NAK: case CP_REJ: if (id == n->lcp_id) { if (code == CP_NAK && ol >= 6 && o[0] == 5) n->magic = rd32(o + 2); lcp_request(n); } break;
    case CP_TERM: cp_send(n, PPP_LCP, CP_TERMACK, (u8)id, 0, 0); link_down(n); break;
    case CP_ECHO: {
        u8 b[64];
        int k = ol > 60 ? 60 : ol;
        cpy(b, o, k);
        if (k >= 4) wr32(b, n->magic);
        cp_send(n, PPP_LCP, CP_ECHOREP, (u8)id, b, k);
        break;
    }
    default: break;
    }
}
static void ipcp_in(NS *n, const u8 *d, int len)
{
    if (len < 4 || !n->lcp_open) return;
    int code = d[0], id = d[1], pl = rd16(d + 2);
    if (pl > len || pl < 4) return;
    const u8 *o = d + 4;
    int ol = pl - 4;
    switch (code) {
    case CP_REQ: {
        u8 rej[48], nak[48];
        int nr = 0, nk = 0;
        for (const u8 *p = o; ol - (int)(p - o) >= 2;) {
            int t = p[0], l = p[1];
            if (l < 2 || l > ol - (int)(p - o)) break;
            if (t == 3 && l == 6) {
                u32 a = rd32(p + 2);
                if (a == 0 && n->cfg_peer) { nak[nk++] = 3; nak[nk++] = 6; wr32(nak + nk, n->cfg_peer); nk += 4; }
                else if (n->cfg_peer && a != n->cfg_peer) { nak[nk++] = 3; nak[nk++] = 6; wr32(nak + nk, n->cfg_peer); nk += 4; }
                else if (a) n->peer_ip = a;
            } else if ((t == 0x81 || t == 0x83) && l == 6 && n->dns && n->cfg_peer) {
                u32 a = rd32(p + 2);
                if (t == 0x81 && a != n->dns) { nak[nk++] = 0x81; nak[nk++] = 6; wr32(nak + nk, n->dns); nk += 4; }
                else if (t == 0x83 && a != 0) { nak[nk++] = 0x83; nak[nk++] = 6; wr32(nak + nk, 0); nk += 4; }
            } else if (nr + l <= 48) { cpy(rej + nr, p, l); nr += l; }
            p += l;
        }
        if (n->ipcp_open) { n->ipcp_open = n->up_flag = 0; n->ipcp_req_ok = 0; ipcp_request(n); }
        if (nr) { cp_send(n, PPP_IPCP, CP_REJ, (u8)id, rej, nr); n->ipcp_peer_ok = 0; }
        else if (nk) { cp_send(n, PPP_IPCP, CP_NAK, (u8)id, nak, nk); n->ipcp_peer_ok = 0; }
        else { cp_send(n, PPP_IPCP, CP_ACK, (u8)id, o, ol); n->ipcp_peer_ok = 1; }
        ipcp_check(n);
        break;
    }
    case CP_ACK: if (id == n->ipcp_id) { n->ipcp_req_ok = 1; ipcp_check(n); } break;
    case CP_NAK:
        if (id == n->ipcp_id) {
            for (const u8 *p = o; ol - (int)(p - o) >= 2;) {
                int t = p[0], l = p[1];
                if (l < 2 || l > ol - (int)(p - o)) break;
                if (t == 3 && l == 6) n->local_ip = rd32(p + 2);
                else if (t == 0x81 && l == 6) n->dns = rd32(p + 2);
                p += l;
            }
            ipcp_request(n);
        }
        break;
    case CP_REJ:
        if (id == n->ipcp_id) {
            for (const u8 *p = o; ol - (int)(p - o) >= 2;) {
                int l = p[1];
                if (l < 2) break;
                if (p[0] == 0x81) n->want_dns = 0;
                p += l;
            }
            ipcp_request(n);
        }
        break;
    case CP_TERM: cp_send(n, PPP_IPCP, CP_TERMACK, (u8)id, 0, 0); n->ipcp_open = n->up_flag = 0; n->ipcp_req_ok = n->ipcp_peer_ok = 0; break;
    default: break;
    }
}

/* ----------------------------------------------------------------- IPv4 out */
static int is_local(const NS *n, u32 a) { return (a >> 24) == 127 || (n->local_ip && a == n->local_ip); }
static u32 src_for(const NS *n, u32 dst) { return (dst >> 24) == 127 ? dst : n->local_ip; }
static void ip_in(NS *n, u8 *p, int len);
/* p holds a complete IPv4 packet in n->pkt (or elsewhere) */
static int route_out(NS *n, u32 dst, const u8 *p, int len)
{
    n->tx_packets++;
    if (is_local(n, dst)) {
        if (n->lo_count >= NS_LOOPS || len > (int)sizeof n->lo[0].d) return NS_NOMEM;
        NS_LOOP *l = &n->lo[(n->lo_head + n->lo_count++) % NS_LOOPS];
        l->len = (u16)len;
        cpy(l->d, p, len);
        return 0;
    }
    if (!n->ipcp_open) return NS_UNREACH;
    ppp_send(n, PPP_IP, p, len);
    return 0;
}
static void loop_run(NS *n)
{
    for (int guard = 0; n->lo_count && guard < 64; guard++) {
        NS_LOOP l = n->lo[n->lo_head];       /* a copy: ip_in may queue more */
        n->lo_head = (u8)((n->lo_head + 1) % NS_LOOPS);
        n->lo_count--;
        ip_in(n, l.d, l.len);
    }
}
/* the payload is at n->pkt + 20 already when `inplace`; otherwise copied from `data` */
static int ip_send(NS *n, u32 src, u32 dst, u8 proto, const u8 *data, int dlen)
{
    u8 *h = n->pkt;
    if (dlen + 20 > (int)sizeof n->pkt) return NS_NOMEM;
    if (data) cpy(h + 20, data, dlen);
    h[0] = 0x45; h[1] = 0;
    wr16(h + 2, 20 + dlen);
    wr16(h + 4, ++n->ip_id);
    wr16(h + 6, 0x4000);
    h[8] = 64; h[9] = proto;
    wr16(h + 10, 0);
    wr32(h + 12, src); wr32(h + 16, dst);
    wr16(h + 10, csum_end(csum_add(0, h, 20)));
    return route_out(n, dst, h, 20 + dlen);
}

/* ---------------------------------------------------------------------- UDP */
static int udp_send(NS *n, u32 src, u16 sport, u32 dst, u16 dport, const u8 *d, int len)
{
    u8 *u = n->pkt + 20;
    if (len > NS_DGMAX) return NS_INVAL;
    wr16(u, sport); wr16(u + 2, dport); wr16(u + 4, 8 + len); wr16(u + 6, 0);
    cpy(u + 8, d, len);
    u16 c = csum_end(csum_add(pseudo(src, dst, 17, 8 + len), u, 8 + len));
    wr16(u + 6, c ? c : 0xFFFF);
    return ip_send(n, src, dst, 17, 0, 8 + len);
}
static void dns_in(NS *n, const u8 *d, int len);
static void udp_in(NS *n, u32 sip, u32 dip, const u8 *u, int len)
{
    if (len < 8) return;
    int sport = rd16(u), dport = rd16(u + 2), ulen = rd16(u + 4);
    if (ulen < 8 || ulen > len) return;
    if (rd16(u + 6) && csum_end(csum_add(pseudo(sip, dip, 17, ulen), u, ulen))) { n->rx_bad++; return; }
    if (dport == n->dns_port && sport == 53) { dns_in(n, u + 8, ulen - 8); return; }
    for (int i = 0; i < NS_SOCKS; i++) {
        NS_SOCK *s = &n->s[i];
        if (s->kind != NS_UDP || s->lport != dport) continue;
        if (s->rip && (s->rip != sip || s->rport != sport)) continue;
        if (s->lip && s->lip != dip && (dip >> 24) != 127) continue;
        if (s->b.u.count >= NS_DGRAMS) return;
        NS_DGRAM *q = &s->b.u.q[(s->b.u.head + s->b.u.count++) % NS_DGRAMS];
        int k = ulen - 8;
        if (k > NS_DGMAX) k = NS_DGMAX;
        q->ip = sip; q->port = (u16)sport; q->len = (u16)k;
        cpy(q->d, u + 8, k);
        return;
    }
}

/* ---------------------------------------------------------------------- TCP */
enum { ST_CLOSED, ST_LISTEN, ST_SYN_SENT, ST_SYN_RCVD, ST_EST, ST_FIN_WAIT1, ST_FIN_WAIT2, ST_CLOSE_WAIT, ST_CLOSING, ST_LAST_ACK, ST_TIME_WAIT };
enum { F_FIN_RCVD = 1, F_CLOSING = 2, F_FIN_SENT = 4, F_ACKNOW = 8, F_USER_CLOSED = 16, F_BOUND = 32, F_NODATA = 64 };
#define TF_FIN 1
#define TF_SYN 2
#define TF_RST 4
#define TF_PSH 8
#define TF_ACK 16

static int tcp_seg(NS *n, u32 src, u16 sport, u32 dst, u16 dport, u32 seq, u32 ack, int flags, u32 wnd, const u8 *d, int len)
{
    u8 *t = n->pkt + 20;
    int hl = (flags & TF_SYN) ? 24 : 20;
    if (len > NS_MSS) len = NS_MSS;
    wr16(t, sport); wr16(t + 2, dport); wr32(t + 4, seq); wr32(t + 8, ack);
    t[12] = (u8)(hl / 4 << 4); t[13] = (u8)flags;
    wr16(t + 14, wnd > 65535 ? 65535 : wnd);
    wr16(t + 16, 0); wr16(t + 18, 0);
    if (hl == 24) { t[20] = 2; t[21] = 4; wr16(t + 22, NS_MSS); }
    if (len) cpy(t + hl, d, len);
    wr16(t + 16, csum_end(csum_add(pseudo(src, dst, 6, hl + len), t, hl + len)));
    return ip_send(n, src, dst, 6, 0, hl + len);
}
static void tcp_rst_for(NS *n, u32 sip, u32 dip, const u8 *t, int plen)
{
    int fl = t[13];
    u32 seq = rd32(t + 4), ack = rd32(t + 8);
    if (fl & TF_ACK) tcp_seg(n, dip, rd16(t + 2), sip, rd16(t), ack, 0, TF_RST, 0, 0, 0);
    else tcp_seg(n, dip, rd16(t + 2), sip, rd16(t), 0, seq + (u32)plen + ((fl & TF_SYN) ? 1 : 0) + ((fl & TF_FIN) ? 1 : 0), TF_RST | TF_ACK, 0, 0, 0);
}
static void sock_reset(NS_SOCK *s) { zero(s, sizeof *s); }
static u32 rx_window(const NS_SOCK *s) { return (u32)(NS_BUF - s->rxlen); }

static void tcp_output(NS *n, int id)
{
    NS_SOCK *s = &n->s[id];
    int st = s->state;
    if (st == ST_SYN_SENT || st == ST_SYN_RCVD || st == ST_CLOSED || st == ST_LISTEN || st == ST_TIME_WAIT) {
        if (st == ST_TIME_WAIT && (s->flags & F_ACKNOW)) goto ack_only;
        return;
    }
    for (;;) {
        u32 inflight = s->snd_nxt - s->snd_una - ((s->flags & F_FIN_SENT) ? 1u : 0u);
        if (s->flags & F_FIN_SENT) break;
        int avail = (int)s->txlen - (int)inflight;
        int room = (int)s->snd_wnd - (int)inflight;
        int len = MIN(MIN(avail, NS_MSS), room);
        if (len <= 0 && avail > 0 && inflight == 0 && s->snd_wnd == 0 && (s->flags & F_NODATA) == 0) len = 1;  /* window probe */
        if (len <= 0) break;
        if (s->snd_nxt == s->snd_una) s->last_tx = n->now;
        tcp_seg(n, s->lip, s->lport, s->rip, s->rport, s->snd_nxt, s->rcv_nxt, TF_ACK | TF_PSH, rx_window(s), s->b.t.tx + inflight, len);
        s->snd_nxt += (u32)len;
        s->flags &= (u8)~F_ACKNOW;
        if (s->snd_wnd == 0) break;
    }
    if ((s->flags & F_CLOSING) && !(s->flags & F_FIN_SENT) && (int)s->txlen == (int)(s->snd_nxt - s->snd_una)) {
        if (s->snd_nxt == s->snd_una) s->last_tx = n->now;
        tcp_seg(n, s->lip, s->lport, s->rip, s->rport, s->snd_nxt, s->rcv_nxt, TF_FIN | TF_ACK, rx_window(s), 0, 0);
        s->snd_nxt++;
        s->flags |= F_FIN_SENT;
        s->flags &= (u8)~F_ACKNOW;
        if (s->state == ST_EST) s->state = ST_FIN_WAIT1;
        else if (s->state == ST_CLOSE_WAIT) s->state = ST_LAST_ACK;
    }
ack_only:
    if (s->flags & F_ACKNOW) {
        tcp_seg(n, s->lip, s->lport, s->rip, s->rport, s->snd_nxt, s->rcv_nxt, TF_ACK, rx_window(s), 0, 0);
        s->flags &= (u8)~F_ACKNOW;
    }
}
static void tcp_fail(NS_SOCK *s, int err)
{
    s->err = err;
    s->state = ST_CLOSED;
    s->txlen = 0;
}
static int find_port_free(NS *n, int kind, u16 port)
{
    for (int i = 0; i < NS_SOCKS; i++) if (n->s[i].kind == kind && n->s[i].lport == port && n->s[i].state != ST_CLOSED) return 0;
    return 1;
}
static u16 ephemeral(NS *n, int kind)
{
    for (int k = 0; k < 16384; k++) {
        u16 p = n->next_port++;
        if (n->next_port < 49152) n->next_port = 49152;
        if (p >= 49152 && find_port_free(n, kind, p)) return p;
    }
    return 0;
}
static void tcp_in(NS *n, u32 sip, u32 dip, u8 *t, int len)
{
    if (len < 20) return;
    int off = (t[12] >> 4) * 4;
    if (off < 20 || off > len) return;
    if (csum_end(csum_add(pseudo(sip, dip, 6, len), t, len))) { n->rx_bad++; return; }
    u16 sport = rd16(t), dport = rd16(t + 2);
    u32 seq = rd32(t + 4), ack = rd32(t + 8), wnd = rd16(t + 14);
    int fl = t[13], plen = len - off;
    const u8 *pl = t + off;
    int id = -1;
    for (int i = 0; i < NS_SOCKS; i++) {
        NS_SOCK *s = &n->s[i];
        if (s->kind == NS_TCP && s->state != ST_LISTEN && s->lport == dport && s->rport == sport && s->rip == sip && s->state != ST_CLOSED) { id = i; break; }
    }
    if (id < 0) {
        for (int i = 0; i < NS_SOCKS; i++) {
            NS_SOCK *s = &n->s[i];
            if (s->kind == NS_TCP && s->state == ST_LISTEN && s->lport == dport && (!s->lip || s->lip == dip)) { id = i; break; }
        }
        if (id < 0 || !(fl & TF_SYN) || (fl & (TF_ACK | TF_RST))) {
            if (!(fl & TF_RST)) tcp_rst_for(n, sip, dip, t, plen);
            return;
        }
        NS_SOCK *l = &n->s[id];
        if (l->acc_n >= l->backlog || l->acc_n >= 4) return;
        int c = -1;
        for (int i = 0; i < NS_SOCKS; i++) if (!n->s[i].kind) { c = i; break; }
        if (c < 0) return;
        NS_SOCK *s = &n->s[c];
        sock_reset(s);
        s->kind = NS_TCP; s->state = ST_SYN_RCVD; s->lip = dip; s->lport = dport; s->rip = sip; s->rport = sport;
        s->flags = F_BOUND;
        s->listener = (u8)(id + 1);
        s->iss = rnd(n);
        s->snd_una = s->iss; s->snd_nxt = s->iss + 1;
        s->rcv_nxt = seq + 1;
        s->snd_wnd = wnd;
        s->rto = 1000; s->last_tx = n->now;
        l->acc[l->acc_n++] = (u8)c;
        tcp_seg(n, dip, dport, sip, sport, s->iss, s->rcv_nxt, TF_SYN | TF_ACK, rx_window(s), 0, 0);
        return;
    }
    NS_SOCK *s = &n->s[id];
    if (fl & TF_RST) {
        if (s->state == ST_SYN_SENT) { if ((fl & TF_ACK) && ack == s->iss + 1) tcp_fail(s, NS_REFUSED); }
        else if (seq == s->rcv_nxt || s->state == ST_SYN_RCVD) tcp_fail(s, NS_RESET);
        return;
    }
    if (s->state == ST_SYN_SENT) {
        if ((fl & TF_SYN) && (fl & TF_ACK) && ack == s->iss + 1) {
            s->rcv_nxt = seq + 1; s->snd_una = ack; s->snd_wnd = wnd;
            s->state = ST_EST; s->retries = 0; s->rto = 1000;
            s->flags |= F_ACKNOW;
            tcp_output(n, id);
        }
        return;
    }
    if (s->state == ST_SYN_RCVD) {
        if (fl & TF_SYN) { tcp_seg(n, s->lip, s->lport, s->rip, s->rport, s->iss, s->rcv_nxt, TF_SYN | TF_ACK, rx_window(s), 0, 0); return; }
        if ((fl & TF_ACK) && ack == s->iss + 1) { s->snd_una = ack; s->state = ST_EST; s->snd_wnd = wnd; s->retries = 0; }
        else return;
    }
    if (fl & TF_SYN) { s->flags |= F_ACKNOW; tcp_output(n, id); return; }
    if (!(fl & TF_ACK)) return;
    /* acknowledgements */
    if (SEQ_LT(s->snd_una, ack) && !SEQ_LT(s->snd_nxt, ack)) {
        u32 acked = ack - s->snd_una;
        int fin_acked = (s->flags & F_FIN_SENT) && ack == s->snd_nxt;
        u32 data = acked - (fin_acked ? 1u : 0u);
        if (data > s->txlen) data = s->txlen;
        mov(s->b.t.tx, s->b.t.tx + data, (int)s->txlen - (int)data);
        s->txlen = (u16)(s->txlen - data);
        s->snd_una = ack;
        s->retries = 0; s->rto = 1000; s->last_tx = n->now;
        if (fin_acked) {
            if (s->state == ST_FIN_WAIT1) s->state = ST_FIN_WAIT2;
            else if (s->state == ST_CLOSING) { s->state = ST_TIME_WAIT; s->last_tx = n->now; }
            else if (s->state == ST_LAST_ACK) s->state = ST_CLOSED;
        }
    }
    if (!SEQ_LT(ack, s->snd_una)) s->snd_wnd = wnd;
    /* data and FIN */
    int fin = (fl & TF_FIN) != 0;
    if (plen > 0 || fin) {
        if (SEQ_LT(seq, s->rcv_nxt)) {
            u32 skip = s->rcv_nxt - seq;
            if (skip >= (u32)plen) {
                if (!(fin && seq + (u32)plen == s->rcv_nxt)) fin = 0;     /* an old FIN is not a new one */
                plen = 0; pl += 0;
            } else { pl += skip; plen -= (int)skip; seq = s->rcv_nxt; }
            s->flags |= F_ACKNOW;
        }
        if (seq != s->rcv_nxt) s->flags |= F_ACKNOW;
        else {
            int ok = s->state == ST_EST || s->state == ST_FIN_WAIT1 || s->state == ST_FIN_WAIT2;
            int take = ok ? MIN(plen, (int)rx_window(s)) : 0;
            if (take > 0 && !(s->flags & F_USER_CLOSED)) { cpy(s->b.t.rx + s->rxlen, pl, take); s->rxlen = (u16)(s->rxlen + take); }
            if (ok || plen == 0) s->rcv_nxt += (u32)take;
            if (plen > 0) s->flags |= F_ACKNOW;
            if (fin && take == plen && !(s->flags & F_FIN_RCVD) && (ok || plen == 0)) {
                s->rcv_nxt++;
                s->flags |= F_FIN_RCVD | F_ACKNOW;
                if (s->state == ST_EST) s->state = ST_CLOSE_WAIT;
                else if (s->state == ST_FIN_WAIT1) s->state = ST_CLOSING;
                else if (s->state == ST_FIN_WAIT2) { s->state = ST_TIME_WAIT; s->last_tx = n->now; }
            } else if (fin) s->flags |= F_ACKNOW;
        }
    }
    tcp_output(n, id);
}
static void tcp_timers(NS *n, int id)
{
    NS_SOCK *s = &n->s[id];
    u32 age = n->now - s->last_tx;
    switch (s->state) {
    case ST_SYN_SENT: case ST_SYN_RCVD:
        if (age >= s->rto) {
            if (++s->retries > 5) { tcp_fail(s, NS_TIMEDOUT); break; }
            s->rto = MIN(s->rto * 2, 8000);
            s->last_tx = n->now;
            if (s->state == ST_SYN_SENT) tcp_seg(n, s->lip, s->lport, s->rip, s->rport, s->iss, 0, TF_SYN, rx_window(s), 0, 0);
            else tcp_seg(n, s->lip, s->lport, s->rip, s->rport, s->iss, s->rcv_nxt, TF_SYN | TF_ACK, rx_window(s), 0, 0);
        }
        break;
    case ST_TIME_WAIT: if (age >= 2000) s->state = ST_CLOSED; break;
    case ST_FIN_WAIT2: if ((s->flags & F_USER_CLOSED) && age >= 60000) s->state = ST_CLOSED; break;
    case ST_EST: case ST_CLOSE_WAIT: case ST_FIN_WAIT1: case ST_CLOSING: case ST_LAST_ACK:
        if (s->snd_nxt != s->snd_una || (s->txlen && s->snd_wnd == 0)) {
            if (age >= s->rto) {
                if (++s->retries > 8) { tcp_fail(s, NS_TIMEDOUT); break; }
                s->rto = MIN(s->rto * 2, 8000);
                s->last_tx = n->now;
                if (s->snd_nxt != s->snd_una) { s->snd_nxt = s->snd_una; s->flags &= (u8)~F_FIN_SENT; }
                tcp_output(n, id);
            }
        } else if (s->flags & F_ACKNOW) tcp_output(n, id);
        else if (s->txlen || (s->flags & F_CLOSING)) tcp_output(n, id);
        break;
    default: break;
    }
    /* an orphan (closed by the program) goes when the connection is over */
    if ((s->flags & F_USER_CLOSED) && s->state == ST_CLOSED) {
        if (s->listener) {
            NS_SOCK *l = &n->s[s->listener - 1];
            for (int i = 0; i < l->acc_n; i++) if (l->acc[i] == id) { l->acc[i] = l->acc[--l->acc_n]; break; }
        }
        sock_reset(s);
    }
}

/* ------------------------------------------------------------------ ICMP/IP */
static void ip_in(NS *n, u8 *p, int len)
{
    if (len < 20 || (p[0] >> 4) != 4) return;
    int ihl = (p[0] & 15) * 4, tl = rd16(p + 2);
    if (ihl < 20 || tl < ihl || tl > len) return;
    if (csum_end(csum_add(0, p, ihl))) { n->rx_bad++; return; }
    if (rd16(p + 6) & 0x3FFF) return;                       /* fragments are not reassembled */
    u32 src = rd32(p + 12), dst = rd32(p + 16);
    if (!is_local(n, dst)) return;
    n->rx_packets++;
    u8 *d = p + ihl;
    int dl = tl - ihl;
    switch (p[9]) {
    case 1:
        if (dl >= 8 && d[0] == 8) {
            d[0] = 0;
            wr16(d + 2, 0);
            wr16(d + 2, csum_end(csum_add(0, d, dl)));
            /* reply in place: the buffer is the receive frame or a loopback slot, both ours to modify */
            u8 *h = p;
            wr32(h + 12, dst); wr32(h + 16, src);
            h[8] = 64;
            wr16(h + 10, 0);
            wr16(h + 10, csum_end(csum_add(0, h, ihl)));
            if (is_local(n, src)) route_out(n, src, h, tl);
            else if (n->ipcp_open) ppp_send(n, PPP_IP, h, tl);
        } else if (dl >= 8 && d[0] == 0) n->ping_rx++;
        break;
    case 17: udp_in(n, src, dst, d, dl); break;
    case 6: tcp_in(n, src, dst, d, dl); break;
    default: break;
    }
}

/* ---------------------------------------------------------------- PPP input */
static void frame_in(NS *n)
{
    int len = n->flen;
    u8 *f = n->frame;
    if (len < 6) return;
    if (fcs16(0xFFFF, f, len) != 0xF0B8) { n->rx_bad++; return; }
    len -= 2;
    int p = 0;
    if (f[0] == 0xFF && f[1] == 0x03) p = 2;
    if (p >= len) return;
    u16 proto;
    if (f[p] & 1) { proto = f[p]; p += 1; }
    else { if (p + 2 > len) return; proto = rd16(f + p); p += 2; }
    switch (proto) {
    case PPP_LCP: lcp_in(n, f + p, len - p); break;
    case PPP_IPCP: ipcp_in(n, f + p, len - p); break;
    case PPP_IP: if (n->ipcp_open) ip_in(n, f + p, len - p); break;
    default:
        if (n->lcp_open && proto != 0xC023) {      /* Protocol-Reject: our id, the rejected packet */
            u8 b[80];
            int k = len - p > 70 ? 70 : len - p;
            wr16(b, proto);
            cpy(b + 2, f + p, k);
            n->lcp_id++;
            cp_send(n, PPP_LCP, CP_PROTOREJ, n->lcp_id, b, k + 2);
        }
    }
}
static void line_byte(NS *n, int c)
{
    static const char hello[] = "CLIENT";
    if (c == 0x7E) {
        if (n->in_frame && n->flen) frame_in(n);
        n->in_frame = 1; n->flen = 0; n->esc = 0; n->cl = 0;
        return;
    }
    if (!n->in_frame) {
        if (n->lcp_open) return;
        /* a Windows direct-cable partner announces itself with CLIENT and waits for CLIENTSERVER */
        if (c == hello[n->cl]) {
            if (++n->cl == 6) {
                static const u8 reply[] = "CLIENTSERVER";
                n->link.put(n->link.ctx, reply, 12);
                n->cl = 0;
            }
        } else n->cl = (c == 'C') ? 1 : 0;
        return;
    }
    if (c == 0x7D) { n->esc = 1; return; }
    if (n->esc) { c ^= 0x20; n->esc = 0; }
    if (n->flen < sizeof n->frame) n->frame[n->flen++] = (u8)c;
    else { n->in_frame = 0; n->flen = 0; }
}

/* --------------------------------------------------------------------- DNS */
static int dns_query(NS *n, int idx)
{
    NS_DNS *e = &n->dns_cache[idx];
    u8 q[96];
    int k = 12, i = 0;
    u16 id = (u16)((++n->dns_qid << 4) | idx);
    zero(q, 12);
    wr16(q, id); wr16(q + 2, 0x0100); wr16(q + 4, 1);
    while (e->name[i]) {
        int j = i;
        while (e->name[j] && e->name[j] != '.') j++;
        if (j == i || j - i > 63 || k + (j - i) + 6 > (int)sizeof q) return NS_INVAL;
        q[k++] = (u8)(j - i);
        cpy(q + k, e->name + i, j - i); k += j - i;
        i = e->name[j] ? j + 1 : j;
    }
    q[k++] = 0;
    wr16(q + k, 1); wr16(q + k + 2, 1); k += 4;
    e->sent = n->now ? n->now : 1;
    return udp_send(n, n->local_ip, n->dns_port, n->dns, 53, q, k);
}
static int dns_skip_name(const u8 *d, int len, int p)
{
    while (p < len) {
        int c = d[p];
        if (c == 0) return p + 1;
        if ((c & 0xC0) == 0xC0) return p + 2;
        p += c + 1;
    }
    return -1;
}
static void dns_in(NS *n, const u8 *d, int len)
{
    if (len < 12) return;
    int id = rd16(d), idx = id & 15;
    if (idx >= NS_DNS_CACHE || n->dns_cache[idx].state != 1) return;
    NS_DNS *e = &n->dns_cache[idx];
    if (!(rd16(d + 2) & 0x8000)) return;
    if ((rd16(d + 2) & 15) != 0) { e->state = 3; return; }
    int qd = rd16(d + 4), an = rd16(d + 6), p = 12;
    for (int i = 0; i < qd; i++) { p = dns_skip_name(d, len, p); if (p < 0) return; p += 4; }
    for (int i = 0; i < an; i++) {
        p = dns_skip_name(d, len, p);
        if (p < 0 || p + 10 > len) break;
        int type = rd16(d + p), rdl = rd16(d + p + 8);
        p += 10;
        if (p + rdl > len) break;
        if (type == 1 && rdl == 4) { e->ip = rd32(d + p); e->state = 2; return; }
        p += rdl;
    }
    e->state = 3;
}
static int lower(int c) { return c >= 'A' && c <= 'Z' ? c + 32 : c; }
static int same(const char *a, const char *b) { while (*a && lower(*a) == lower(*b)) { a++; b++; } return !*a && !*b; }
int ns_resolve(NS *n, const char *name, u32 *ip)
{
    int dots = 0, digits = 1, len = slen(name);
    if (!len || len >= (int)sizeof n->dns_cache[0].name) return NS_NOHOST;
    for (int i = 0; i < len; i++) { if (name[i] == '.') dots++; else if (name[i] < '0' || name[i] > '9') digits = 0; }
    if (digits && dots == 3) {
        u32 v = 0, part = 0, parts = 0;
        for (int i = 0; i <= len; i++) {
            if (i == len || name[i] == '.') { if (part > 255) return NS_NOHOST; v = v << 8 | part; part = 0; parts++; }
            else part = part * 10 + (u32)(name[i] - '0');
        }
        if (parts != 4) return NS_NOHOST;
        *ip = v;
        return 0;
    }
    if (same(name, "localhost")) { *ip = NS_LOOPBACK; return 0; }
    for (int i = 0; i < NS_DNS_CACHE; i++) {
        NS_DNS *e = &n->dns_cache[i];
        if (e->state && same(e->name, name)) {
            if (e->state == 2) { *ip = e->ip; return 0; }
            if (e->state == 3) { e->state = 0; return NS_NOHOST; }
            return NS_AGAIN;
        }
    }
    if (!n->ipcp_open || !n->dns) return NS_UNREACH;
    int v = -1;
    for (int i = 0; i < NS_DNS_CACHE; i++) if (!n->dns_cache[i].state) { v = i; break; }
    if (v < 0) { v = (int)(rnd(n) % NS_DNS_CACHE); }
    NS_DNS *e = &n->dns_cache[v];
    zero(e, sizeof *e);
    cpy(e->name, name, len + 1);
    e->state = 1;
    if (dns_query(n, v) < 0) { e->state = 0; return NS_NOHOST; }
    return NS_AGAIN;
}

/* ---------------------------------------------------------------- poll/init */
void ns_init(NS *n, const NS_LINK *link, u32 seed)
{
    zero(n, (int)sizeof *n);
    n->link = *link;
    n->seed = seed ? seed : 0x1234567u;
    n->magic = rnd(n);
    n->next_port = 49152 + (u16)(rnd(n) % 4000);
    n->dns_port = 53000 + (u16)(rnd(n) % 1000);
    n->ip_id = (u16)rnd(n);
    n->want_dns = 1;
}
void ns_configure(NS *n, u32 local, u32 peer, u32 dns)
{
    n->cfg_local = n->local_ip = local;
    n->cfg_peer = n->peer_ip = peer;
    if (dns) { n->dns = dns; n->want_dns = peer ? 0 : 1; }
    if (peer) n->want_dns = 0;
}
void ns_poll(NS *n, u32 now)
{
    int c, got = 0;
    n->now = now;
    if (n->link.get) while (got++ < 256 && (c = n->link.get(n->link.ctx)) >= 0) line_byte(n, c);
    if (n->link.put) {
        if (!n->lcp_open || !(n->lcp_req_ok && n->lcp_peer_ok)) {
            if (!n->lcp_sent || now - n->lcp_sent >= 3000) lcp_request(n);
        } else if (!n->ipcp_open && (!n->ipcp_sent || now - n->ipcp_sent >= 3000)) ipcp_request(n);
    }
    loop_run(n);
    for (int i = 0; i < NS_SOCKS; i++) if (n->s[i].kind == NS_TCP) tcp_timers(n, i);
    for (int i = 0; i < NS_DNS_CACHE; i++) {
        NS_DNS *e = &n->dns_cache[i];
        if (e->state == 1 && now - e->sent >= 2000) {
            if (++e->tries >= 3) e->state = 3;
            else dns_query(n, i);
        }
    }
    loop_run(n);
}
int ns_is_up(const NS *n) { return n->ipcp_open; }
u32 ns_local_ip(const NS *n) { return n->local_ip; }
u32 ns_dns_server(const NS *n) { return n->dns; }

/* ---------------------------------------------------------------- sockets */
static NS_SOCK *get(NS *n, int s)
{
    if (s < 0 || s >= NS_SOCKS || !n->s[s].kind || (n->s[s].flags & F_USER_CLOSED)) return 0;
    return &n->s[s];
}
int ns_socket(NS *n, int kind)
{
    if (kind != NS_TCP && kind != NS_UDP) return NS_INVAL;
    for (int i = 0; i < NS_SOCKS; i++) {
        if (n->s[i].kind) continue;
        sock_reset(&n->s[i]);
        n->s[i].kind = (u8)kind;
        n->s[i].state = ST_CLOSED;
        n->s[i].rto = 1000;
        return i;
    }
    return NS_NOMEM;
}
int ns_bind(NS *n, int id, u32 ip, u16 port)
{
    NS_SOCK *s = get(n, id);
    if (!s) return NS_BADSOCK;
    if (s->flags & F_BOUND) return NS_INVAL;
    if (!port) port = ephemeral(n, s->kind);
    else for (int i = 0; i < NS_SOCKS; i++)
        if (i != id && n->s[i].kind == s->kind && n->s[i].lport == port && n->s[i].state != ST_CLOSED && n->s[i].state != ST_TIME_WAIT &&
            (!n->s[i].lip || !ip || n->s[i].lip == ip)) return NS_INUSE;
    if (!port) return NS_NOMEM;
    s->lip = ip; s->lport = port; s->flags |= F_BOUND;
    return 0;
}
int ns_listen(NS *n, int id, int backlog)
{
    NS_SOCK *s = get(n, id);
    if (!s || s->kind != NS_TCP) return NS_BADSOCK;
    if (!(s->flags & F_BOUND)) { int r = ns_bind(n, id, 0, 0); if (r < 0) return r; }
    s->state = ST_LISTEN;
    s->backlog = (u8)(backlog < 1 ? 1 : backlog > 4 ? 4 : backlog);
    return 0;
}
int ns_accept(NS *n, int id, u32 *rip, u16 *rport)
{
    NS_SOCK *l = get(n, id);
    if (!l || l->state != ST_LISTEN) return NS_INVAL;
    for (int i = 0; i < l->acc_n; i++) {
        NS_SOCK *c = &n->s[l->acc[i]];
        if (c->state == ST_SYN_RCVD) continue;
        int cid = l->acc[i];
        if (rip) *rip = c->rip;
        if (rport) *rport = c->rport;
        l->acc[i] = l->acc[--l->acc_n];
        c->listener = 0;
        return cid;
    }
    return NS_AGAIN;
}
int ns_connect(NS *n, int id, u32 ip, u16 port)
{
    NS_SOCK *s = get(n, id);
    if (!s) return NS_BADSOCK;
    if (s->kind == NS_UDP) {
        if (!(s->flags & F_BOUND)) { int r = ns_bind(n, id, 0, 0); if (r < 0) return r; }
        s->rip = ip; s->rport = port;
        return 0;
    }
    if (s->state != ST_CLOSED || s->err) return NS_INVAL;
    if (!is_local(n, ip) && !n->ipcp_open) return NS_UNREACH;
    if (!(s->flags & F_BOUND)) { int r = ns_bind(n, id, 0, 0); if (r < 0) return r; }
    s->lip = src_for(n, ip);
    s->rip = ip; s->rport = port;
    s->iss = rnd(n);
    s->snd_una = s->iss; s->snd_nxt = s->iss + 1;
    s->state = ST_SYN_SENT;
    s->last_tx = n->now; s->rto = 1000; s->retries = 0;
    tcp_seg(n, s->lip, s->lport, s->rip, s->rport, s->iss, 0, TF_SYN, rx_window(s), 0, 0);
    loop_run(n);
    return 0;
}
int ns_connect_status(NS *n, int id)
{
    NS_SOCK *s = get(n, id);
    if (!s) return NS_BADSOCK;
    if (s->kind != NS_TCP) return 0;
    if (s->err) return s->err;
    if (s->state == ST_SYN_SENT || s->state == ST_SYN_RCVD) return NS_AGAIN;
    if (s->state == ST_CLOSED || s->state == ST_LISTEN) return NS_NOTCONN;
    return 0;
}
int ns_send(NS *n, int id, const void *p, int len)
{
    NS_SOCK *s = get(n, id);
    if (!s) return NS_BADSOCK;
    if (len < 0) return NS_INVAL;
    if (s->kind == NS_UDP) return s->rip ? ns_sendto(n, id, p, len, s->rip, s->rport) : NS_NOTCONN;
    if (s->err) return s->err;
    if (s->state == ST_SYN_SENT || s->state == ST_SYN_RCVD) return NS_AGAIN;
    if (s->state != ST_EST && s->state != ST_CLOSE_WAIT) return NS_NOTCONN;
    if (s->flags & F_CLOSING) return NS_NOTCONN;
    int room = NS_BUF - s->txlen, k = MIN(len, room);
    if (len == 0) return 0;
    if (k <= 0) return NS_AGAIN;
    cpy(s->b.t.tx + s->txlen, p, k);
    s->txlen = (u16)(s->txlen + k);
    tcp_output(n, id);
    loop_run(n);
    return k;
}
int ns_recv(NS *n, int id, void *p, int len)
{
    NS_SOCK *s = get(n, id);
    if (!s) return NS_BADSOCK;
    if (s->kind == NS_UDP) return ns_recvfrom(n, id, p, len, 0, 0);
    if (s->rxlen) {
        int k = MIN(len, (int)s->rxlen);
        cpy(p, s->b.t.rx, k);
        mov(s->b.t.rx, s->b.t.rx + k, s->rxlen - k);
        s->rxlen = (u16)(s->rxlen - k);
        if (s->state == ST_EST || s->state == ST_FIN_WAIT1 || s->state == ST_FIN_WAIT2) { s->flags |= F_ACKNOW; tcp_output(n, id); loop_run(n); }
        return k;
    }
    if (s->err) return s->err;
    if (s->flags & F_FIN_RCVD) return 0;
    if (s->state == ST_CLOSED) return NS_NOTCONN;
    if (s->state == ST_SYN_SENT || s->state == ST_SYN_RCVD) return NS_AGAIN;
    return NS_AGAIN;
}
int ns_sendto(NS *n, int id, const void *p, int len, u32 ip, u16 port)
{
    NS_SOCK *s = get(n, id);
    if (!s || s->kind != NS_UDP) return NS_BADSOCK;
    if (!(s->flags & F_BOUND)) { int r = ns_bind(n, id, 0, 0); if (r < 0) return r; }
    if (!is_local(n, ip) && !n->ipcp_open) return NS_UNREACH;
    u32 src = s->lip ? s->lip : src_for(n, ip);
    int r = udp_send(n, src, s->lport, ip, port, p, len);
    loop_run(n);
    return r < 0 ? r : len;
}
int ns_recvfrom(NS *n, int id, void *p, int len, u32 *ip, u16 *port)
{
    NS_SOCK *s = get(n, id);
    if (!s || s->kind != NS_UDP) return NS_BADSOCK;
    if (!s->b.u.count) return NS_AGAIN;
    NS_DGRAM *q = &s->b.u.q[s->b.u.head];
    int k = MIN(len, (int)q->len);
    cpy(p, q->d, k);
    if (ip) *ip = q->ip;
    if (port) *port = q->port;
    s->b.u.head = (u8)((s->b.u.head + 1) % NS_DGRAMS);
    s->b.u.count--;
    return k;
}
int ns_available(NS *n, int id)
{
    NS_SOCK *s = get(n, id);
    if (!s) return NS_BADSOCK;
    if (s->kind == NS_UDP) return s->b.u.count ? s->b.u.q[s->b.u.head].len : 0;
    return s->rxlen;
}
int ns_shutdown(NS *n, int id)
{
    NS_SOCK *s = get(n, id);
    if (!s || s->kind != NS_TCP) return NS_BADSOCK;
    if (s->state == ST_EST || s->state == ST_CLOSE_WAIT) { s->flags |= F_CLOSING; tcp_output(n, id); loop_run(n); }
    return 0;
}
int ns_close(NS *n, int id)
{
    NS_SOCK *s = get(n, id);
    if (!s) return NS_BADSOCK;
    if (s->kind == NS_UDP) { sock_reset(s); return 0; }
    switch (s->state) {
    case ST_LISTEN:
        for (int i = 0; i < s->acc_n; i++) {
            NS_SOCK *c = &n->s[s->acc[i]];
            c->listener = 0;
            if (c->state != ST_CLOSED) tcp_seg(n, c->lip, c->lport, c->rip, c->rport, c->snd_nxt, c->rcv_nxt, TF_RST | TF_ACK, 0, 0, 0);
            sock_reset(c);
        }
        sock_reset(s);
        break;
    case ST_CLOSED: case ST_SYN_SENT: sock_reset(s); break;
    case ST_TIME_WAIT: s->flags |= F_USER_CLOSED; break;
    default:
        s->flags |= F_USER_CLOSED | F_CLOSING;
        s->rxlen = 0;
        if (s->state == ST_SYN_RCVD) s->state = ST_SYN_RCVD;
        else tcp_output(n, id);
        loop_run(n);
    }
    return 0;
}
int ns_info(NS *n, int id, NS_SOCKINFO *i)
{
    NS_SOCK *s = get(n, id);
    if (!s) return NS_BADSOCK;
    i->lip = s->lip; i->rip = s->rip; i->lport = s->lport; i->rport = s->rport; i->kind = s->kind; i->state = s->state;
    return 0;
}
int ns_ping(NS *n, u32 dst, u16 seq)
{
    u8 e[16] = { 8, 0, 0, 0, 0x4E, 0x50 };
    if (!is_local(n, dst) && !n->ipcp_open) return NS_UNREACH;
    wr16(e + 6, seq);
    for (int i = 8; i < 16; i++) e[i] = (u8)i;
    wr16(e + 2, csum_end(csum_add(0, e, 16)));
    int r = ip_send(n, src_for(n, dst), dst, 1, e, 16);
    loop_run(n);
    return r;
}
