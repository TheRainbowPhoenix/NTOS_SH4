package java.net;
import java.io.Closeable;
import java.io.IOException;
import java.io.InputStream;
import java.io.OutputStream;
/** A TCP client socket (blocking, with timeouts) over Net: BSD sockets on a PC, net.sys (PPP) on Neptune. */
public class Socket implements Closeable {
    int fd = -1;
    int timeout;
    boolean inShut, outShut;
    private boolean bound, connected, closed;
    private InetAddress raddr, laddr;
    private int rport, lport = -1;
    private boolean noDelay, keepAlive, reuse;
    private int sndBuf = 4096, rcvBuf = 4096, linger = -1;
    private InputStream in;
    private OutputStream out;

    public Socket() { }
    public Socket(String host, int port) throws UnknownHostException, IOException { this(InetAddress.getByName(host), port); }
    public Socket(InetAddress a, int port) throws IOException { this(a, port, null, 0); }
    public Socket(String host, int port, InetAddress local, int lp) throws IOException { this(InetAddress.getByName(host), port, local, lp); }
    public Socket(InetAddress a, int port, InetAddress local, int lp) throws IOException {
        if (port < 0 || port > 0xFFFF) throw new IllegalArgumentException("port out of range:" + port);
        try {
            if (local != null || lp != 0) bind(new InetSocketAddress(local, lp));
            connect(new InetSocketAddress(a, port));
        } catch (IOException e) { try { close(); } catch (IOException x) { } throw e; }
    }
    /** a connection accepted by ServerSocket */
    Socket(int fd, int ip, int port) {
        this.fd = fd; connected = bound = true;
        raddr = new Inet4Address(Net.bytes(ip), null); rport = port;
        local();
    }
    private void create() throws IOException {
        if (closed) throw new SocketException("Socket is closed");
        if (fd >= 0) return;
        fd = Net.socket(Net.TCP);
        if (fd < 0) { int c = fd; fd = -1; throw Net.serror(c, "socket"); }
    }
    private void local() {
        int[] o = new int[4];
        if (Net.info(fd, o) == 0) { laddr = new Inet4Address(Net.bytes(o[0]), null); lport = o[1]; }
    }
    public void bind(SocketAddress a) throws IOException {
        if (closed) throw new SocketException("Socket is closed");
        if (bound) throw new SocketException("Already bound");
        InetSocketAddress s = a == null ? new InetSocketAddress(0) : (InetSocketAddress) a;
        if (s.isUnresolved()) throw new SocketException("Unresolved address");
        create();
        int r = Net.bind(fd, Net.ip(s.getAddress().addr), s.getPort());
        if (r < 0) throw Net.error(r, "bind");
        bound = true;
        local();
    }
    public void connect(SocketAddress a) throws IOException { connect(a, 0); }
    public void connect(SocketAddress a, int ms) throws IOException {
        if (a == null) throw new IllegalArgumentException("connect: The address can't be null");
        if (ms < 0) throw new IllegalArgumentException("connect: timeout can't be negative");
        if (closed) throw new SocketException("Socket is closed");
        if (connected) throw new SocketException("already connected");
        if (!(a instanceof InetSocketAddress)) throw new IllegalArgumentException("Unsupported address type");
        InetSocketAddress s = (InetSocketAddress) a;
        if (s.isUnresolved()) throw new UnknownHostException(s.getHostName());
        create();
        InetAddress t = s.getAddress();
        int r = Net.connect(fd, t.isAnyLocalAddress() ? 0x7F000001 : Net.ip(t.addr), s.getPort(), ms);
        if (r < 0) throw Net.error(r, "connect timed out");
        raddr = t; rport = s.getPort(); connected = bound = true;
        local();
    }
    public InputStream getInputStream() throws IOException {
        if (closed) throw new SocketException("Socket is closed");
        if (!connected) throw new SocketException("Socket is not connected");
        if (inShut) throw new SocketException("Socket input is shutdown");
        if (in == null) in = new SocketInputStream(this);
        return in;
    }
    public OutputStream getOutputStream() throws IOException {
        if (closed) throw new SocketException("Socket is closed");
        if (!connected) throw new SocketException("Socket is not connected");
        if (outShut) throw new SocketException("Socket output is shutdown");
        if (out == null) out = new SocketOutputStream(this);
        return out;
    }
    public void shutdownInput() throws IOException {
        if (closed) throw new SocketException("Socket is closed");
        if (!connected) throw new SocketException("Socket is not connected");
        if (inShut) throw new SocketException("Socket input is already shutdown");
        inShut = true;
    }
    public void shutdownOutput() throws IOException {
        if (closed) throw new SocketException("Socket is closed");
        if (!connected) throw new SocketException("Socket is not connected");
        if (outShut) throw new SocketException("Socket output is already shutdown");
        outShut = true;
        Net.shutdown(fd);
    }
    public synchronized void close() throws IOException {
        if (closed) return;
        closed = true;
        if (fd >= 0) { Net.close(fd); fd = -1; }
    }
    public InetAddress getInetAddress() { return connected ? raddr : null; }
    public InetAddress getLocalAddress() {
        if (laddr != null) return laddr;
        return new Inet4Address(new byte[4], "0.0.0.0");
    }
    public int getPort() { return connected ? rport : 0; }
    public int getLocalPort() { return bound ? lport : -1; }
    public SocketAddress getRemoteSocketAddress() { return connected ? new InetSocketAddress(raddr, rport) : null; }
    public SocketAddress getLocalSocketAddress() { return bound ? new InetSocketAddress(getLocalAddress(), lport) : null; }
    public boolean isConnected() { return connected; }
    public boolean isBound() { return bound; }
    public boolean isClosed() { return closed; }
    public boolean isInputShutdown() { return inShut; }
    public boolean isOutputShutdown() { return outShut; }
    public void setSoTimeout(int ms) throws SocketException {
        if (closed) throw new SocketException("Socket is closed");
        if (ms < 0) throw new IllegalArgumentException("timeout can't be negative");
        timeout = ms;
    }
    public int getSoTimeout() throws SocketException { if (closed) throw new SocketException("Socket is closed"); return timeout; }
    public void setTcpNoDelay(boolean on) throws SocketException { if (closed) throw new SocketException("Socket is closed"); noDelay = on; }
    public boolean getTcpNoDelay() throws SocketException { if (closed) throw new SocketException("Socket is closed"); return noDelay; }
    public void setKeepAlive(boolean on) throws SocketException { if (closed) throw new SocketException("Socket is closed"); keepAlive = on; }
    public boolean getKeepAlive() throws SocketException { if (closed) throw new SocketException("Socket is closed"); return keepAlive; }
    public void setReuseAddress(boolean on) throws SocketException { if (closed) throw new SocketException("Socket is closed"); reuse = on; }
    public boolean getReuseAddress() throws SocketException { if (closed) throw new SocketException("Socket is closed"); return reuse; }
    public void setSoLinger(boolean on, int secs) throws SocketException { if (closed) throw new SocketException("Socket is closed"); linger = on ? secs : -1; }
    public int getSoLinger() throws SocketException { if (closed) throw new SocketException("Socket is closed"); return linger; }
    public void setSendBufferSize(int n) throws SocketException { if (n <= 0) throw new IllegalArgumentException("negative send size"); sndBuf = n; }
    public int getSendBufferSize() throws SocketException { return sndBuf; }
    public void setReceiveBufferSize(int n) throws SocketException { if (n <= 0) throw new IllegalArgumentException("invalid receive size"); rcvBuf = n; }
    public int getReceiveBufferSize() throws SocketException { return rcvBuf; }
    public String toString() {
        if (connected) return "Socket[addr=" + raddr + ",port=" + rport + ",localport=" + lport + "]";
        return "Socket[unconnected]";
    }
}
