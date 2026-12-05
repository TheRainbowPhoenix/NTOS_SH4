package java.io;
public class BufferedReader extends Reader {
    private Reader in; private char[] cb; private int nc, pos; private boolean skipLF;
    public BufferedReader(Reader in) { this(in, 512); }
    public BufferedReader(Reader in, int n) { if (n <= 0) throw new IllegalArgumentException("Buffer size <= 0"); this.in = in; cb = new char[n]; }
    private void chk() throws IOException { if (in == null) throw new IOException("Stream closed"); }
    private boolean fill() throws IOException { int n = in.read(cb, 0, cb.length); if (n <= 0) return false; nc = n; pos = 0; return true; }
    public int read() throws IOException {
        chk();
        for (;;) {
            if (pos >= nc && !fill()) return -1;
            if (skipLF) { skipLF = false; if (cb[pos] == '\n') { pos++; continue; } }
            return cb[pos++];
        }
    }
    public int read(char[] b, int off, int len) throws IOException {
        chk(); if (len == 0) return 0;
        if (pos >= nc && !fill()) return -1;
        int n = Math.min(len, nc - pos); System.arraycopy(cb, pos, b, off, n); pos += n; return n;
    }
    public String readLine() throws IOException {
        chk(); StringBuffer sb = null;
        for (;;) {
            if (pos >= nc && !fill()) return sb != null && sb.length() > 0 ? sb.toString() : null;
            if (skipLF) { skipLF = false; if (cb[pos] == '\n') pos++; if (pos >= nc) continue; }
            int i = pos; while (i < nc && cb[i] != '\n' && cb[i] != '\r') i++;
            if (i < nc) {
                char c = cb[i]; String s = new String(cb, pos, i - pos); pos = i + 1; if (c == '\r') skipLF = true;
                return sb == null ? s : sb.append(s).toString();
            }
            if (sb == null) sb = new StringBuffer(); sb.append(cb, pos, nc - pos); pos = nc;
        }
    }
    public boolean ready() throws IOException { chk(); return pos < nc || in.ready(); }
    public void close() throws IOException { if (in != null) in.close(); in = null; }
}
