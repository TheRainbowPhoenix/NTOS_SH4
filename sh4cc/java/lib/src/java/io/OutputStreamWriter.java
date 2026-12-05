package java.io;
public class OutputStreamWriter extends Writer {
    private OutputStream out; private boolean latin; private int hi = -1;
    public OutputStreamWriter(OutputStream out) { this.out = out; }
    public OutputStreamWriter(OutputStream out, String cs) throws UnsupportedEncodingException {
        this.out = out; String u = cs.toUpperCase();
        if (u.equals("ISO-8859-1") || u.equals("US-ASCII") || u.equals("ISO8859_1") || u.equals("ASCII") || u.equals("LATIN1")) latin = true;
        else if (!(u.equals("UTF-8") || u.equals("UTF8"))) throw new UnsupportedEncodingException(cs);
    }
    public String getEncoding() { return latin ? "ISO8859_1" : "UTF8"; }
    public void write(char[] b, int off, int len) throws IOException {
        if (out == null) throw new IOException("Stream closed");
        byte[] t = new byte[len * 3 + 4]; int n = 0;
        for (int i = 0; i < len; i++) {
            int c = b[off + i];
            if (latin) { t[n++] = (byte) (c < 256 ? c : '?'); continue; }
            if (hi >= 0) { if (c >= 0xdc00 && c < 0xe000) { int cp = 0x10000 + ((hi - 0xd800) << 10) + (c - 0xdc00); t[n++] = (byte) (0xf0 | (cp >> 18)); t[n++] = (byte) (0x80 | ((cp >> 12) & 0x3f)); t[n++] = (byte) (0x80 | ((cp >> 6) & 0x3f)); t[n++] = (byte) (0x80 | (cp & 0x3f)); hi = -1; continue; } t[n++] = '?'; hi = -1; }
            if (c < 0x80) t[n++] = (byte) c;
            else if (c < 0x800) { t[n++] = (byte) (0xc0 | (c >> 6)); t[n++] = (byte) (0x80 | (c & 0x3f)); }
            else if (c >= 0xd800 && c < 0xdc00) hi = c;
            else if (c >= 0xdc00 && c < 0xe000) t[n++] = '?';
            else { t[n++] = (byte) (0xe0 | (c >> 12)); t[n++] = (byte) (0x80 | ((c >> 6) & 0x3f)); t[n++] = (byte) (0x80 | (c & 0x3f)); }
        }
        out.write(t, 0, n);
    }
    public void flush() throws IOException { if (out != null) out.flush(); }
    public void close() throws IOException { if (out != null) { out.flush(); out.close(); } out = null; }
}
