package java.io;
public class BufferedOutputStream extends FilterOutputStream {
    protected byte[] buf; protected int count;
    public BufferedOutputStream(OutputStream out) { this(out, 512); }
    public BufferedOutputStream(OutputStream out, int n) { super(out); if (n <= 0) throw new IllegalArgumentException("Buffer size <= 0"); buf = new byte[n]; }
    private void flushBuffer() throws IOException { if (count > 0) { out.write(buf, 0, count); count = 0; } }
    public void write(int b) throws IOException { if (count >= buf.length) flushBuffer(); buf[count++] = (byte) b; }
    public void write(byte[] b, int off, int len) throws IOException {
        if (len >= buf.length) { flushBuffer(); out.write(b, off, len); return; }
        if (len > buf.length - count) flushBuffer();
        System.arraycopy(b, off, buf, count, len); count += len;
    }
    public void flush() throws IOException { flushBuffer(); out.flush(); }
}
