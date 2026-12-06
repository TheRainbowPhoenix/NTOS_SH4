package java.net;
import java.io.Closeable;
import java.io.IOException;
public class DatagramSocket implements Closeable {
    private int fd = -1, lport = -1, timeout, cport = -1;
    private InetAddress laddr, caddr;
    private boolean bound, closed, bcast, reuse;
    public DatagramSocket() throws SocketException { this(new InetSocketAddress(0)); }
    public DatagramSocket(int port) throws SocketException { this(new InetSocketAddress(port)); }
    public DatagramSocket(int port, InetAddress a) throws SocketException { this(new InetSocketAddress(a, port)); }
    public DatagramSocket(SocketAddress a) throws SocketException { if (a != null) bind(a); }
    public synchronized void bind(SocketAddress a) throws SocketException {
        if (closed) throw new SocketException("Socket is closed");
        if (bound) throw new SocketException("already bound");
        InetSocketAddress s = a == null ? new InetSocketAddress(0) : (InetSocketAddress) a;
        if (s.isUnresolved()) throw new SocketException("Unresolved address");
        fd = Net.socket(Net.UDP);
        if (fd < 0) { int c = fd; fd = -1; throw Net.serror(c, "socket"); }
        int r = Net.bind(fd, Net.ip(s.getAddress().addr), s.getPort());
        if (r < 0) { Net.close(fd); fd = -1; throw Net.serror(r, "bind"); }
        bound = true;
        int[] o = new int[4];
        if (Net.info(fd, o) == 0) { laddr = new Inet4Address(Net.bytes(o[0]), null); lport = o[1]; }
    }
    public void connect(InetAddress a, int port) { caddr = a; cport = port; }
    public void connect(SocketAddress a) throws SocketException {
        InetSocketAddress s = (InetSocketAddress) a;
        if (s.isUnresolved()) throw new SocketException("Unresolved address");
        connect(s.getAddress(), s.getPort());
    }
    public void disconnect() { caddr = null; cport = -1; }
    public boolean isConnected() { return caddr != null; }
    public InetAddress getInetAddress() { return caddr; }
    public int getPort() { return cport; }
    public void send(DatagramPacket p) throws IOException {
        if (closed) throw new SocketException("Socket is closed");
        InetAddress to = p.getAddress();
        int port = p.getPort();
        if (to == null) { to = caddr; port = cport; }
        if (to == null) throw new IllegalArgumentException("Address not set");
        if (port < 0) throw new IllegalArgumentException("port out of range:" + port);
        int r = Net.sendto(fd, p.getData(), p.getOffset(), p.getLength(), to.isAnyLocalAddress() ? 0x7F000001 : Net.ip(to.addr), port);
        if (r < 0) throw Net.error(r, "send failed");
    }
    public synchronized void receive(DatagramPacket p) throws IOException {
        if (closed) throw new SocketException("Socket is closed");
        int[] from = new int[2];
        int n = Net.recvfrom(fd, p.buf, p.offset, p.bufLength, timeout, from);
        if (n < 0) throw Net.error(n, "Receive timed out");
        p.length = n;
        p.address = new Inet4Address(Net.bytes(from[0]), null);
        p.port = from[1];
    }
    public void close() { if (!closed) { closed = true; if (fd >= 0) { Net.close(fd); fd = -1; } } }
    public boolean isClosed() { return closed; }
    public boolean isBound() { return bound; }
    public int getLocalPort() { return closed ? -1 : bound ? lport : 0; }
    public InetAddress getLocalAddress() { return closed ? null : laddr; }
    public SocketAddress getLocalSocketAddress() { return bound && !closed ? new InetSocketAddress(laddr, lport) : null; }
    public SocketAddress getRemoteSocketAddress() { return caddr == null ? null : new InetSocketAddress(caddr, cport); }
    public synchronized void setSoTimeout(int ms) throws SocketException { if (ms < 0) throw new IllegalArgumentException("timeout < 0"); timeout = ms; }
    public synchronized int getSoTimeout() throws SocketException { return timeout; }
    public void setBroadcast(boolean on) throws SocketException { bcast = on; }
    public boolean getBroadcast() throws SocketException { return bcast; }
    public void setReuseAddress(boolean on) throws SocketException { reuse = on; }
    public boolean getReuseAddress() throws SocketException { return reuse; }
}
