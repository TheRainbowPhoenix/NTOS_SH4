package java.net;
import java.io.IOException;
import java.io.OutputStream;
class SocketOutputStream extends OutputStream {
    private Socket s;
    SocketOutputStream(Socket s) { this.s = s; }
    public void write(int b) throws IOException { write(new byte[] { (byte) b }, 0, 1); }
    public void write(byte[] b) throws IOException { write(b, 0, b.length); }
    public void write(byte[] b, int off, int len) throws IOException {
        if (b == null) throw new NullPointerException();
        if (off < 0 || len < 0 || len > b.length - off) throw new IndexOutOfBoundsException();
        if (s.isClosed()) throw new SocketException("Socket closed");
        if (s.outShut) throw new SocketException("Socket output is shutdown");
        if (len == 0) return;
        int r = Net.write(s.fd, b, off, len);
        if (r < 0) throw Net.error(r, "Write timed out");
    }
    public void flush() throws IOException { }
    public void close() throws IOException { s.close(); }
}
