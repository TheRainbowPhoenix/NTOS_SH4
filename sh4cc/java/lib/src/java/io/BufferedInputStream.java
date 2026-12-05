package java.io;
public class BufferedInputStream extends FilterInputStream {
    protected byte[] buf; protected int count, pos;
    public BufferedInputStream(InputStream in) { this(in, 512); }
    public BufferedInputStream(InputStream in, int n) { super(in); if (n <= 0) throw new IllegalArgumentException("Buffer size <= 0"); buf = new byte[n]; }
    private boolean fill() throws IOException { int n = in.read(buf, 0, buf.length); if (n <= 0) return false; count = n; pos = 0; return true; }
    public int read() throws IOException { if (pos >= count && !fill()) return -1; return buf[pos++] & 0xff; }
    public int read(byte[] b, int off, int len) throws IOException {
        if (len == 0) return 0;
        if (pos >= count && !fill()) return -1;
        int n = Math.min(len, count - pos); System.arraycopy(buf, pos, b, off, n); pos += n; return n;
    }
    public int available() throws IOException { return count - pos + in.available(); }
}
