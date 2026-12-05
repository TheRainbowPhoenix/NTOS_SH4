package java.io;
public class ByteArrayOutputStream extends OutputStream {
    protected byte[] buf; protected int count;
    public ByteArrayOutputStream() { buf = new byte[32]; }
    public ByteArrayOutputStream(int n) { if (n < 0) throw new IllegalArgumentException("Negative initial size: " + n); buf = new byte[n < 1 ? 1 : n]; }
    private void room(int n) { if (count + n > buf.length) { byte[] b = new byte[Math.max(buf.length * 2, count + n)]; System.arraycopy(buf, 0, b, 0, count); buf = b; } }
    public void write(int b) { room(1); buf[count++] = (byte) b; }
    public void write(byte[] b, int off, int len) { room(len); System.arraycopy(b, off, buf, count, len); count += len; }
    public void writeTo(OutputStream o) throws IOException { o.write(buf, 0, count); }
    public void reset() { count = 0; }
    public byte[] toByteArray() { byte[] r = new byte[count]; System.arraycopy(buf, 0, r, 0, count); return r; }
    public int size() { return count; }
    public String toString() { return new String(buf, 0, count); }
    public void close() { }
}
