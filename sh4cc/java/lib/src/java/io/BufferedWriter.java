package java.io;
public class BufferedWriter extends Writer {
    private Writer out; private char[] cb; private int n;
    public BufferedWriter(Writer out) { this(out, 512); }
    public BufferedWriter(Writer out, int sz) { if (sz <= 0) throw new IllegalArgumentException("Buffer size <= 0"); this.out = out; cb = new char[sz]; }
    private void flushBuf() throws IOException { if (out == null) throw new IOException("Stream closed"); if (n > 0) { out.write(cb, 0, n); n = 0; } }
    public void write(int c) throws IOException { if (n >= cb.length) flushBuf(); cb[n++] = (char) c; }
    public void write(char[] b, int off, int len) throws IOException {
        if (len >= cb.length) { flushBuf(); out.write(b, off, len); return; }
        if (len > cb.length - n) flushBuf();
        System.arraycopy(b, off, cb, n, len); n += len;
    }
    public void newLine() throws IOException { write('\n'); }
    public void flush() throws IOException { flushBuf(); out.flush(); }
    public void close() throws IOException { if (out != null) { flushBuf(); out.close(); out = null; } }
}
