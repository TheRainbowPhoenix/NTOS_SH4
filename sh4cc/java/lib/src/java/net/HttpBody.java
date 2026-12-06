package java.net;
import java.io.IOException;
import java.io.InputStream;
/** the body of an HTTP response: fixed length, chunked, or until the connection closes */
class HttpBody extends InputStream {
    private InputStream in;
    private long remain;
    private boolean chunked, eof;
    HttpBody(InputStream in, long length, boolean chunked) { this.in = in; this.remain = length; this.chunked = chunked; if (!chunked && length == 0) eof = true; }
    static String readLine(InputStream in) throws IOException {
        StringBuffer sb = new StringBuffer();
        for (;;) {
            int c = in.read();
            if (c < 0) return sb.length() == 0 ? null : sb.toString();
            if (c == '\n') break;
            if (c != '\r') sb.append((char) c);
            if (sb.length() > 16384) throw new IOException("HTTP header line too long");
        }
        return sb.toString();
    }
    public int read() throws IOException { byte[] b = new byte[1]; return read(b, 0, 1) <= 0 ? -1 : (b[0] & 255); }
    public int read(byte[] b) throws IOException { return read(b, 0, b.length); }
    public int read(byte[] b, int off, int len) throws IOException {
        if (len == 0) return 0;
        if (eof) return -1;
        if (chunked) {
            if (remain == 0) {
                String l = readLine(in);
                if (l == null) { eof = true; throw new IOException("Premature EOF"); }
                int semi = l.indexOf(';');
                if (semi >= 0) l = l.substring(0, semi);
                try { remain = Long.parseLong(l.trim(), 16); } catch (NumberFormatException e) { throw new IOException("Bogus chunk size"); }
                if (remain == 0) { String t; while ((t = readLine(in)) != null && t.length() > 0) { } eof = true; return -1; }
            }
            int n = in.read(b, off, (int) Math.min((long) len, remain));
            if (n < 0) { eof = true; throw new IOException("Premature EOF"); }
            remain -= n;
            if (remain == 0) readLine(in);
            return n;
        }
        if (remain < 0) { int n = in.read(b, off, len); if (n < 0) eof = true; return n; }
        int n = in.read(b, off, (int) Math.min((long) len, remain));
        if (n < 0) { eof = true; return -1; }
        remain -= n;
        if (remain == 0) eof = true;
        return n;
    }
    public int available() throws IOException { return eof ? 0 : (chunked ? 0 : (int) Math.min((long) in.available(), remain < 0 ? Integer.MAX_VALUE : remain)); }
    public void close() throws IOException { in.close(); }
}
