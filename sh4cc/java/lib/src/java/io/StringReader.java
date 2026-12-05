package java.io;
public class StringReader extends Reader {
    private String s; private int pos, mark;
    public StringReader(String s) { this.s = s; }
    public int read() throws IOException { if (s == null) throw new IOException("Stream closed"); return pos < s.length() ? s.charAt(pos++) : -1; }
    public int read(char[] b, int off, int len) throws IOException {
        if (s == null) throw new IOException("Stream closed");
        if (len == 0) return 0;
        if (pos >= s.length()) return -1;
        int n = Math.min(len, s.length() - pos); s.getChars(pos, pos + n, b, off); pos += n; return n;
    }
    public boolean ready() { return true; }
    public boolean markSupported() { return true; }
    public void mark(int l) { mark = pos; }
    public void reset() { pos = mark; }
    public void close() { s = null; }
}
