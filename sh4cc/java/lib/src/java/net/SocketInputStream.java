package java.net;
import java.io.IOException;
import java.io.InputStream;
class SocketInputStream extends InputStream {
    private Socket s;
    SocketInputStream(Socket s) { this.s = s; }
    public int read() throws IOException { byte[] b = new byte[1]; return read(b, 0, 1) <= 0 ? -1 : (b[0] & 255); }
    public int read(byte[] b) throws IOException { return read(b, 0, b.length); }
    public int read(byte[] b, int off, int len) throws IOException {
        if (b == null) throw new NullPointerException();
        if (off < 0 || len < 0 || len > b.length - off) throw new IndexOutOfBoundsException();
        if (s.isClosed()) throw new SocketException("Socket closed");
        if (len == 0) return 0;
        if (s.inShut) return -1;
        int n = Net.read(s.fd, b, off, len, s.timeout);
        if (n < 0) throw Net.error(n, "Read timed out");
        return n == 0 ? -1 : n;
    }
    public int available() throws IOException {
        if (s.isClosed()) throw new SocketException("Socket closed");
        if (s.inShut) return 0;
        int n = Net.available(s.fd);
        return n < 0 ? 0 : n;
    }
    public void close() throws IOException { s.close(); }
}
