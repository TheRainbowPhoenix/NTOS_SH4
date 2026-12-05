package java.io;
public class ByteArrayInputStream extends InputStream {
    protected byte[] buf; protected int pos, count, mark;
    public ByteArrayInputStream(byte[] b) { buf = b; count = b.length; }
    public ByteArrayInputStream(byte[] b, int off, int len) { buf = b; pos = off; count = Math.min(off + len, b.length); mark = off; }
    public int read() { return pos < count ? (buf[pos++] & 0xff) : -1; }
    public int read(byte[] b, int off, int len) {
        if (pos >= count) return -1;
        if (len > count - pos) len = count - pos;
        System.arraycopy(buf, pos, b, off, len); pos += len; return len;
    }
    public int available() { return count - pos; }
    public long skip(long n) { long k = Math.min(n, count - pos); if (k < 0) k = 0; pos += (int) k; return k; }
    public boolean markSupported() { return true; }
    public void mark(int l) { mark = pos; }
    public void reset() { pos = mark; }
    public void close() { }
}
