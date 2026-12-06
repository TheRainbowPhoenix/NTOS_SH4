package java.net;
public class InetSocketAddress extends SocketAddress {
    private String hostname;
    private InetAddress addr;
    private int port;
    private static int check(int port) { if (port < 0 || port > 0xFFFF) throw new IllegalArgumentException("port out of range:" + port); return port; }
    public InetSocketAddress(int port) { this((InetAddress) null, port); }
    public InetSocketAddress(InetAddress a, int port) {
        this.port = check(port);
        this.addr = a == null ? new Inet4Address(new byte[4], "0.0.0.0") : a;
    }
    public InetSocketAddress(String host, int port) {
        if (host == null) throw new IllegalArgumentException("hostname can't be null");
        this.port = check(port);
        try { addr = InetAddress.getByName(host); } catch (UnknownHostException e) { hostname = host; }
    }
    private InetSocketAddress(int port, String host) { this.port = port; this.hostname = host; }
    public static InetSocketAddress createUnresolved(String host, int port) {
        if (host == null) throw new IllegalArgumentException("hostname can't be null");
        return new InetSocketAddress(check(port), host);
    }
    public final int getPort() { return port; }
    public final InetAddress getAddress() { return addr; }
    public final String getHostName() { return hostname != null ? hostname : addr.getHostName(); }
    public final String getHostString() { return hostname != null ? hostname : addr.host != null ? addr.host : addr.getHostAddress(); }
    public final boolean isUnresolved() { return addr == null; }
    public String toString() { return addr == null ? hostname + ":" + port : addr.toString() + ":" + port; }
    public final boolean equals(Object o) {
        if (!(o instanceof InetSocketAddress)) return false;
        InetSocketAddress s = (InetSocketAddress) o;
        if (port != s.port) return false;
        if (addr != null) return addr.equals(s.addr);
        return s.addr == null && hostname.equalsIgnoreCase(s.hostname);
    }
    public final int hashCode() { return addr != null ? addr.hashCode() + port : hostname.toLowerCase().hashCode() + port; }
}
