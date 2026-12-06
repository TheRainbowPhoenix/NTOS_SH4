package java.nio.charset;

import java.nio.ByteBuffer;
import java.nio.CharBuffer;

/** UTF-8, ISO-8859-1, US-ASCII and UTF-16 (BE, LE, and BOM-marked). */
public class Charset implements Comparable<Charset> {
    private final String name; private final int kind;       // 0 UTF-8, 1 Latin-1, 2 ASCII, 3 UTF-16BE (with BOM on output), 4 UTF-16BE, 5 UTF-16LE
    Charset(String n, int k) { name = n; kind = k; }
    public static final Charset UTF_8 = new Charset("UTF-8", 0);
    static final Charset LATIN1 = new Charset("ISO-8859-1", 1);
    static final Charset ASCII = new Charset("US-ASCII", 2);
    static final Charset U16 = new Charset("UTF-16", 3);
    static final Charset U16BE = new Charset("UTF-16BE", 4);
    static final Charset U16LE = new Charset("UTF-16LE", 5);

    public static Charset defaultCharset() { return UTF_8; }
    public static boolean isSupported(String n) { return lookup(n) != null; }
    private static Charset lookup(String n) {
        if (n == null) throw new IllegalArgumentException("Null charset name");
        String u = n.toUpperCase();
        if (u.equals("UTF-8") || u.equals("UTF8")) return UTF_8;
        if (u.equals("ISO-8859-1") || u.equals("ISO8859_1") || u.equals("LATIN1") || u.equals("ISO_8859_1") || u.equals("L1")) return LATIN1;
        if (u.equals("US-ASCII") || u.equals("ASCII") || u.equals("ISO646-US")) return ASCII;
        if (u.equals("UTF-16") || u.equals("UTF16")) return U16;
        if (u.equals("UTF-16BE") || u.equals("UNICODEBIGUNMARKED")) return U16BE;
        if (u.equals("UTF-16LE") || u.equals("UNICODELITTLEUNMARKED")) return U16LE;
        return null;
    }
    public static Charset forName(String n) {
        Charset c = lookup(n);
        if (c == null) throw new UnsupportedCharsetException(n);
        return c;
    }
    public final String name() { return name; }
    public String displayName() { return name; }
    public final String toString() { return name; }
    public boolean canEncode() { return true; }
    public int compareTo(Charset o) { return name.compareToIgnoreCase(o.name); }
    public boolean equals(Object o) { return o instanceof Charset && ((Charset) o).name.equals(name); }
    public int hashCode() { return name.hashCode(); }
    public ByteBuffer encode(String s) { return ByteBuffer.wrap(encodeStr(s, this)); }
    public ByteBuffer encode(CharBuffer cb) { return encode(cb.toString()); }
    public CharBuffer decode(ByteBuffer bb) {
        byte[] b = new byte[bb.remaining()];
        bb.get(b);
        return CharBuffer.wrap(decodeStr(b, 0, b.length, this).toCharArray());
    }

    // ---- the codecs (also what String.getBytes(cs) and new String(bytes, cs) use) ----
    static byte[] encodeName(String s, String cs) throws java.io.UnsupportedEncodingException {
        Charset c = lookup(cs);
        if (c == null) throw new java.io.UnsupportedEncodingException(cs);
        return encodeStr(s, c);
    }
    static String decodeName(byte[] b, int off, int len, String cs) throws java.io.UnsupportedEncodingException {
        Charset c = lookup(cs);
        if (c == null) throw new java.io.UnsupportedEncodingException(cs);
        return decodeStr(b, off, len, c);
    }
    static byte[] encodeCs(String s, Charset c) { return encodeStr(s, c); }
    static String decodeCs(byte[] b, int off, int len, Charset c) { return decodeStr(b, off, len, c); }

    public static byte[] encodeStr(String s, Charset c) {
        int n = s.length();
        java.io.ByteArrayOutputStream o = new java.io.ByteArrayOutputStream(n + 8);
        if (c.kind == 0) {
            for (int i = 0; i < n; i++) {
                int ch = s.charAt(i);
                if (ch >= 0xd800 && ch < 0xdc00 && i + 1 < n && s.charAt(i + 1) >= 0xdc00 && s.charAt(i + 1) < 0xe000) { ch = 0x10000 + ((ch - 0xd800) << 10) + (s.charAt(++i) - 0xdc00); }
                else if (ch >= 0xd800 && ch < 0xe000) ch = '?';
                if (ch < 0x80) o.write(ch);
                else if (ch < 0x800) { o.write(0xc0 | (ch >> 6)); o.write(0x80 | (ch & 0x3f)); }
                else if (ch < 0x10000) { o.write(0xe0 | (ch >> 12)); o.write(0x80 | ((ch >> 6) & 0x3f)); o.write(0x80 | (ch & 0x3f)); }
                else { o.write(0xf0 | (ch >> 18)); o.write(0x80 | ((ch >> 12) & 0x3f)); o.write(0x80 | ((ch >> 6) & 0x3f)); o.write(0x80 | (ch & 0x3f)); }
            }
        } else if (c.kind == 1 || c.kind == 2) {
            int max = c.kind == 1 ? 0xff : 0x7f;
            for (int i = 0; i < n; i++) {
                int ch = s.charAt(i);
                if (ch >= 0xd800 && ch < 0xdc00 && i + 1 < n && s.charAt(i + 1) >= 0xdc00 && s.charAt(i + 1) < 0xe000) { o.write('?'); i++; }   /* a pair is one character */
                else o.write(ch > max ? '?' : ch);
            }
        } else {
            boolean le = c.kind == 5;
            if (c.kind == 3) { o.write(0xfe); o.write(0xff); }
            for (int i = 0; i < n; i++) {
                int ch = s.charAt(i);
                if (le) { o.write(ch & 0xff); o.write(ch >> 8); } else { o.write(ch >> 8); o.write(ch & 0xff); }
            }
        }
        return o.toByteArray();
    }
    public static String decodeStr(byte[] b, int off, int len, Charset c) {
        StringBuffer sb = new StringBuffer(len);
        int end = off + len;
        if (c.kind == 0) {
            int i = off;
            if (len >= 3 && (b[i] & 0xff) == 0xef && (b[i + 1] & 0xff) == 0xbb && (b[i + 2] & 0xff) == 0xbf) { /* keep the BOM as Java does */ }
            while (i < end) {
                int x = b[i++] & 0xff;
                if (x < 0x80) { sb.append((char) x); continue; }
                int n = (x & 0xe0) == 0xc0 ? 1 : (x & 0xf0) == 0xe0 ? 2 : (x & 0xf8) == 0xf0 ? 3 : 0;
                if (n == 0 || i + n > end) { sb.append('�'); continue; }
                int cp = x & (0x3f >> n);
                boolean bad = false;
                for (int k = 0; k < n; k++) { int d = b[i + k] & 0xff; if ((d & 0xc0) != 0x80) { bad = true; break; } cp = (cp << 6) | (d & 0x3f); }
                if (bad) { sb.append('�'); continue; }
                i += n;
                if (cp >= 0x10000) { cp -= 0x10000; sb.append((char) (0xd800 | (cp >> 10))); sb.append((char) (0xdc00 | (cp & 0x3ff))); }
                else sb.append((char) cp);
            }
        } else if (c.kind == 1) {
            for (int i = off; i < end; i++) sb.append((char) (b[i] & 0xff));
        } else if (c.kind == 2) {
            for (int i = off; i < end; i++) { int x = b[i] & 0xff; sb.append(x > 0x7f ? '�' : (char) x); }
        } else {
            boolean le = c.kind == 5;
            int i = off;
            if (c.kind == 3 && len >= 2) {
                if ((b[i] & 0xff) == 0xff && (b[i + 1] & 0xff) == 0xfe) { le = true; i += 2; }
                else if ((b[i] & 0xff) == 0xfe && (b[i + 1] & 0xff) == 0xff) i += 2;
            }
            for (; i + 1 < end; i += 2) {
                int x = le ? ((b[i + 1] & 0xff) << 8) | (b[i] & 0xff) : ((b[i] & 0xff) << 8) | (b[i + 1] & 0xff);
                sb.append((char) x);
            }
        }
        return sb.toString();
    }
}
