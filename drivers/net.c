/* net.sys: \Device\Net0 (\??\NET), the TCP/IP stack of drivers/net/netstack.c on the PPP link of the board
 * (a second UART, or USB CDC-ACM serial, as the ClassPad's own firmware used for PPP and Telnet). Without a link
 * device the sockets still work over loopback. The stack is allocated on first use: 60 KiB is a lot on a small
 * arena, and most boots never ask for a socket. */
#include <ddk.h>
#include <neptuneio.h>
#include "net/netstack.c"

static NS *ns;
static volatile int busy, missed;
static int have_link;

static void link_put(void *c, const u8 *p, int n) { (void)c; while (n-- > 0) HalLinkPutc(*p++); }
static int link_get(void *c) { (void)c; return HalLinkGetc(); }

static void tick(void)
{
    if (!ns) return;
    if (busy) { missed = 1; return; }
    busy = 1;
    ns_poll(ns, KeQueryTickCount() * 10u);
    busy = 0;
}
static int ensure(void)
{
    if (ns) return 1;
    NS *n = ExAllocatePoolWithTag(sizeof(NS), 0x7465654Eu);
    if (!n) return 0;
    NS_LINK l = { 0, 0, 0 };
    have_link = HalLinkPresent();
    if (have_link) { l.put = link_put; l.get = link_get; }
    ns_init(n, &l, KeQueryTickCount() * 2654435761u + 1);
    ns = n;
    return 1;
}
static void call(NET_CALL *c)
{
    NS_SOCKINFO si;
    u32 ip, k;
    u16 port;
    int r = 0, len = c->Length;
    if (len < 0) len = 0;
    if (len > NET_DATA_MAX) len = NET_DATA_MAX;
    ns_poll(ns, KeQueryTickCount() * 10u);
    switch (c->Op) {
    case NETOP_SOCKET: r = ns_socket(ns, (int)c->A); break;
    case NETOP_BIND: r = ns_bind(ns, c->Sock, c->A, (u16)c->B); break;
    case NETOP_LISTEN: r = ns_listen(ns, c->Sock, (int)c->A); break;
    case NETOP_ACCEPT: r = ns_accept(ns, c->Sock, &ip, &port); if (r >= 0) { c->A = ip; c->B = port; } break;
    case NETOP_CONNECT: r = ns_connect(ns, c->Sock, c->A, (u16)c->B); break;
    case NETOP_CSTATUS: r = ns_connect_status(ns, c->Sock); break;
    case NETOP_SEND: r = ns_send(ns, c->Sock, c->Data, len); break;
    case NETOP_RECV: r = ns_recv(ns, c->Sock, c->Data, len); break;
    case NETOP_SENDTO: r = ns_sendto(ns, c->Sock, c->Data, len, c->A, (u16)c->B); break;
    case NETOP_RECVFROM: r = ns_recvfrom(ns, c->Sock, c->Data, len, &ip, &port); if (r >= 0) { c->A = ip; c->B = port; } break;
    case NETOP_AVAIL: r = ns_available(ns, c->Sock); break;
    case NETOP_SHUTDOWN: r = ns_shutdown(ns, c->Sock); break;
    case NETOP_CLOSE: r = ns_close(ns, c->Sock); break;
    case NETOP_INFO:
        r = ns_info(ns, c->Sock, &si);
        if (r == 0) { c->A = si.lip; c->B = si.lport; c->C = si.rip; c->D = si.rport; }
        break;
    case NETOP_RESOLVE: c->Data[NET_DATA_MAX - 1] = 0; r = ns_resolve(ns, (const char *)c->Data, &ip); if (r == 0) c->A = ip; break;
    case NETOP_STATUS: c->A = (u32)ns_is_up(ns); c->B = ns_local_ip(ns); c->C = ns_dns_server(ns); c->D = (u32)have_link; break;
    case NETOP_CONFIG: ns_configure(ns, c->A, c->B, c->C); break;
    case NETOP_PING: r = ns_ping(ns, c->A, (u16)c->B); c->Length = (int)ns->ping_rx; break;
    default: r = NS_INVAL;
    }
    c->Result = r;
    (void)k;
}
static NTSTATUS net_control(PDEVICE_OBJECT d, PIRP irp)
{
    UNREFERENCED(d);
    if (irp->Code != IOCTL_NET_CALL || !irp->Buffer || irp->Length < sizeof(NET_CALL))
        return IoCompleteRequest(irp, STATUS_INVALID_DEVICE_REQUEST, 0);
    if (!ensure()) return IoCompleteRequest(irp, STATUS_NO_MEMORY, 0);
    NET_CALL *c = irp->Buffer;
    /* the tick callback skips its poll while a call is in progress */
    busy = 1;
    call(c);
    busy = 0;
    if (irp->OutBuffer && irp->OutBuffer != irp->Buffer && irp->OutLength >= sizeof(NET_CALL)) memcpy(irp->OutBuffer, c, sizeof(NET_CALL));
    return IoCompleteRequest(irp, STATUS_SUCCESS, sizeof(NET_CALL));
}
DRIVER_ENTRY(net)
{
    PDEVICE_OBJECT dev;
    Driver->MajorFunction[IRP_MJ_DEVICE_CONTROL] = net_control;
    NTSTATUS st = IoCreateDevice(Driver, 0, "\\Device\\Net0", &dev);
    if (NT_SUCCESS(st)) { IoCreateSymbolicLink("\\??\\NET", "\\Device\\Net0"); KeRegisterTickCallback(tick); }
    return st;
}
