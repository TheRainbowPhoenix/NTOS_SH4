package java.net;
public final class DatagramPacket {
    byte[] buf;
    int offset, length, bufLength, port = -1;
    InetAddress address;
    public DatagramPacket(byte[] buf, int offset, int length) { setData(buf, offset, length); }
    public DatagramPacket(byte[] buf, int length) { this(buf, 0, length); }
    public DatagramPacket(byte[] buf, int offset, int length, InetAddress a, int port) { setData(buf, offset, length); setAddress(a); setPort(port); }
    public DatagramPacket(byte[] buf, int length, InetAddress a, int port) { this(buf, 0, length, a, port); }
    public DatagramPacket(byte[] buf, int offset, int length, SocketAddress s) { setData(buf, offset, length); setSocketAddress(s); }
    public DatagramPacket(byte[] buf, int length, SocketAddress s) { this(buf, 0, length, s); }
    public synchronized InetAddress getAddress() { return address; }
    public synchronized int getPort() { return port; }
    public synchronized byte[] getData() { return buf; }
    public synchronized int getOffset() { return offset; }
    public synchronized int getLength() { return length; }
    public synchronized void setData(byte[] b, int off, int len) {
        if (len < 0 || off < 0 || (len + off) < 0 || ((len + off) > b.length)) throw new IllegalArgumentException("illegal length or offset");
        buf = b; length = len; bufLength = len; offset = off;
    }
    public synchronized void setData(byte[] b) {
        if (b == null) throw new NullPointerException("null packet buffer");
        buf = b; offset = 0; length = b.length; bufLength = b.length;
    }
    public synchronized void setAddress(InetAddress a) { address = a; }
    public synchronized void setPort(int p) {
        if (p < 0 || p > 0xFFFF) throw new IllegalArgumentException("Port out of range:" + p);
        port = p;
    }
    public synchronized void setSocketAddress(SocketAddress a) {
        if (a == null) throw new IllegalArgumentException("unsupported address type");
        if (!(a instanceof InetSocketAddress)) throw new IllegalArgumentException("unsupported address type");
        InetSocketAddress s = (InetSocketAddress) a;
        if (s.isUnresolved()) throw new IllegalArgumentException("unresolved address");
        setAddress(s.getAddress()); setPort(s.getPort());
    }
    public synchronized SocketAddress getSocketAddress() { return new InetSocketAddress(getAddress(), getPort()); }
    public synchronized void setLength(int len) {
        if ((len + offset) > buf.length || len < 0 || (len + offset) < 0) throw new IllegalArgumentException("illegal length");
        length = len; bufLength = len;
    }
}
