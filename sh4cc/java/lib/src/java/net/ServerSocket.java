package java.net;
import java.io.Closeable;
import java.io.IOException;
public class ServerSocket implements Closeable {
    private int fd = -1, lport = -1, timeout;
    private InetAddress laddr;
    private boolean bound, closed, reuse = true;
    public ServerSocket() throws IOException { }
    public ServerSocket(int port) throws IOException { this(port, 50, null); }
    public ServerSocket(int port, int backlog) throws IOException { this(port, backlog, null); }
    public ServerSocket(int port, int backlog, InetAddress a) throws IOException {
        if (port < 0 || port > 0xFFFF) throw new IllegalArgumentException("Port value out of range: " + port);
        try { bind(new InetSocketAddress(a, port), backlog); } catch (IOException e) { close(); throw e; }
    }
    public void bind(SocketAddress a) throws IOException { bind(a, 50); }
    public void bind(SocketAddress a, int backlog) throws IOException {
        if (closed) throw new SocketException("Socket is closed");
        if (bound) throw new SocketException("Already bound");
        InetSocketAddress s = a == null ? new InetSocketAddress(0) : (InetSocketAddress) a;
        if (s.isUnresolved()) throw new SocketException("Unresolved address");
        fd = Net.socket(Net.TCP);
        if (fd < 0) { int c = fd; fd = -1; throw Net.error(c, "socket"); }
        int r = Net.bind(fd, Net.ip(s.getAddress().addr), s.getPort());
        if (r >= 0) r = Net.listen(fd, backlog < 1 ? 50 : backlog);
        if (r < 0) throw Net.error(r, "bind");
        bound = true;
        int[] o = new int[4];
        if (Net.info(fd, o) == 0) { laddr = new Inet4Address(Net.bytes(o[0]), null); lport = o[1]; }
    }
    public Socket accept() throws IOException {
        if (closed) throw new SocketException("Socket is closed");
        if (!bound) throw new SocketException("Socket is not bound yet");
        int[] peer = new int[2];
        int c = Net.accept(fd, timeout, peer);
        if (c < 0) throw Net.error(c, "Accept timed out");
        return new Socket(c, peer[0], peer[1]);
    }
    public void close() throws IOException {
        if (closed) return;
        closed = true;
        if (fd >= 0) { Net.close(fd); fd = -1; }
    }
    public InetAddress getInetAddress() { return bound ? laddr : null; }
    public int getLocalPort() { return bound ? lport : -1; }
    public SocketAddress getLocalSocketAddress() { return bound ? new InetSocketAddress(laddr, lport) : null; }
    public boolean isBound() { return bound; }
    public boolean isClosed() { return closed; }
    public void setSoTimeout(int ms) throws SocketException {
        if (closed) throw new SocketException("Socket is closed");
        if (ms < 0) throw new IllegalArgumentException("timeout < 0");
        timeout = ms;
    }
    public int getSoTimeout() throws IOException { if (closed) throw new SocketException("Socket is closed"); return timeout; }
    public void setReuseAddress(boolean on) throws SocketException { reuse = on; }
    public boolean getReuseAddress() throws SocketException { return reuse; }
    public String toString() { return bound ? "ServerSocket[addr=" + laddr + ",localport=" + lport + "]" : "ServerSocket[unbound]"; }
}
