package java.io;
/* UTF-8 (and Latin-1 for ISO-8859-1 / US-ASCII names) */
public class InputStreamReader extends Reader {
    private InputStream in; private boolean latin; private byte[] buf = new byte[256]; private int pos, cnt; private int pend = -1;
    public InputStreamReader(InputStream in) { this.in = in; }
    public InputStreamReader(InputStream in, String cs) throws UnsupportedEncodingException {
        this.in = in; String u = cs.toUpperCase();
        if (u.equals("ISO-8859-1") || u.equals("US-ASCII") || u.equals("ISO8859_1") || u.equals("ASCII") || u.equals("LATIN1")) latin = true;
        else if (!(u.equals("UTF-8") || u.equals("UTF8"))) throw new UnsupportedEncodingException(cs);
    }
    public String getEncoding() { return latin ? "ISO8859_1" : "UTF8"; }
    private int nextByte() throws IOException {
        if (pos >= cnt) { cnt = in.read(buf, 0, buf.length); pos = 0; if (cnt <= 0) { cnt = 0; return -1; } }
        return buf[pos++] & 0xff;
    }
    public int read() throws IOException {
        if (in == null) throw new IOException("Stream closed");
        if (pend >= 0) { int c = pend; pend = -1; return c; }
        int b = nextByte();
        if (b < 0x80 || latin) return b;
        int n = (b & 0xe0) == 0xc0 ? 1 : ((b & 0xf0) == 0xe0 ? 2 : ((b & 0xf8) == 0xf0 ? 3 : 0));
        if (n == 0) return 0xfffd;
        int cp = b & (0x3f >> n);
        for (int i = 0; i < n; i++) { int d = nextByte(); if (d < 0 || (d & 0xc0) != 0x80) return 0xfffd; cp = (cp << 6) | (d & 0x3f); }
        if (cp >= 0x10000) { cp -= 0x10000; pend = 0xdc00 | (cp & 0x3ff); return 0xd800 | (cp >> 10); }
        return cp;
    }
    public int read(char[] b, int off, int len) throws IOException {
        if (len == 0) return 0;
        int c = read(); if (c < 0) return -1;
        b[off] = (char) c; int n = 1;
        while (n < len && (pos < cnt || pend >= 0)) { c = read(); if (c < 0) break; b[off + n++] = (char) c; }
        return n;
    }
    public boolean ready() throws IOException { return pos < cnt || pend >= 0 || in.available() > 0; }
    public void close() throws IOException { if (in != null) in.close(); in = null; }
}
