package java.net;
import java.io.IOException;
/** IPv4 only. Names are resolved through net.sys (DNS over the PPP link) or the host's resolver on a PC. */
public class InetAddress implements java.io.Serializable {
    byte[] addr;
    String host;
    InetAddress(byte[] a, String h) { addr = a; host = h; }

    static byte[] parseLiteral(String s) {
        int n = s.length(), part = 0, parts = 0, digits = 0;
        if (n < 7 || n > 15) return null;
        byte[] r = new byte[4];
        for (int i = 0; i <= n; i++) {
            char c = i < n ? s.charAt(i) : '.';
            if (c == '.') {
                if (digits == 0 || parts > 3 || part > 255) return null;
                r[parts++] = (byte) part;
                part = 0; digits = 0;
                if (i == n && parts != 4) return null;
            } else if (c >= '0' && c <= '9') { part = part * 10 + (c - '0'); digits++; if (digits > 3) return null; }
            else return null;
        }
        return parts == 4 ? r : null;
    }
    public static InetAddress getByName(String host) throws UnknownHostException {
        if (host == null || host.length() == 0) return getLoopbackAddress();
        byte[] lit = parseLiteral(host);
        if (lit != null) return new Inet4Address(lit, null);
        if (host.charAt(0) == '[' && host.charAt(host.length() - 1) == ']') throw new UnknownHostException(host + ": IPv6 is not supported");
        int[] ip = new int[1];
        int r = Net.resolve(host, 10000, ip);
        if (r < 0) throw new UnknownHostException(r == Net.UNREACH ? host + ": Network is unreachable (no PPP link or DNS server)" : host);
        return new Inet4Address(Net.bytes(ip[0]), host);
    }
    public static InetAddress[] getAllByName(String host) throws UnknownHostException { return new InetAddress[] { getByName(host) }; }
    public static InetAddress getByAddress(byte[] a) throws UnknownHostException { return getByAddress(null, a); }
    public static InetAddress getByAddress(String host, byte[] a) throws UnknownHostException {
        if (a == null || a.length != 4) throw new UnknownHostException("addr is of illegal length");
        return new Inet4Address((byte[]) a.clone(), host);
    }
    public static InetAddress getLoopbackAddress() { return new Inet4Address(new byte[] { 127, 0, 0, 1 }, "localhost"); }
    public static InetAddress getLocalHost() throws UnknownHostException {
        int[] st = new int[4];
        if (Net.status(st) == 0 && st[1] != 0 && st[1] != 0x7F000001) return new Inet4Address(Net.bytes(st[1]), "neptune");
        return getLoopbackAddress();
    }
    public byte[] getAddress() { return (byte[]) addr.clone(); }
    public String getHostAddress() { return (addr[0] & 255) + "." + (addr[1] & 255) + "." + (addr[2] & 255) + "." + (addr[3] & 255); }
    public String getHostName() {
        if (host == null && isLoopbackAddress()) host = "localhost";      /* the JDK caches the reverse lookup the same way */
        return host != null ? host : getHostAddress();
    }
    public String getCanonicalHostName() { return getHostName(); }
    public boolean isAnyLocalAddress() { return Net.ip(addr) == 0; }
    public boolean isLoopbackAddress() { return (addr[0] & 255) == 127; }
    public boolean isLinkLocalAddress() { return (addr[0] & 255) == 169 && (addr[1] & 255) == 254; }
    public boolean isSiteLocalAddress() {
        int a = addr[0] & 255, b = addr[1] & 255;
        return a == 10 || (a == 172 && (b & 0xF0) == 16) || (a == 192 && b == 168);
    }
    public boolean isMulticastAddress() { return ((addr[0] & 255) & 0xF0) == 224; }
    /** loopback is always reachable; otherwise echo requests are sent over the PPP link (a PC build cannot send them) */
    public boolean isReachable(int timeout) throws IOException {
        if (timeout < 0) throw new IllegalArgumentException("timeout can't be negative");
        if (isLoopbackAddress()) return true;
        int ip = Net.ip(addr), before = Net.ping(ip, 1), t0 = Net.millis();
        if (before < 0) return false;
        while (Net.millis() - t0 < timeout) {
            if (Net.ping(ip, 2) > before) return true;
            try { Thread.sleep(50); } catch (InterruptedException e) { }
        }
        return false;
    }
    public int hashCode() { return Net.ip(addr); }
    public boolean equals(Object o) { return o instanceof InetAddress && Net.ip(((InetAddress) o).addr) == Net.ip(addr); }
    public String toString() { return (host != null ? host : "") + "/" + getHostAddress(); }
}
