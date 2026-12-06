package java.net;
import java.io.UnsupportedEncodingException;
public class URLDecoder {
    private URLDecoder() { }
    public static String decode(String s) { try { return decode(s, "UTF-8"); } catch (UnsupportedEncodingException e) { return s; } }
    public static String decode(String s, String enc) throws UnsupportedEncodingException {
        if (enc.length() == 0) throw new UnsupportedEncodingException("URLDecoder: empty string enc parameter");
        int n = s.length();
        StringBuffer out = new StringBuffer(n > 500 ? n / 2 : n);
        byte[] bytes = null;
        int i = 0;
        while (i < n) {
            char c = s.charAt(i);
            if (c == '+') { out.append(' '); i++; }
            else if (c == '%') {
                if (bytes == null) bytes = new byte[(n - i) / 3];
                int pos = 0;
                while (i + 2 < n && c == '%') {
                    int v;
                    try { v = Integer.parseInt(s.substring(i + 1, i + 3), 16); }
                    catch (NumberFormatException e) { throw new IllegalArgumentException("URLDecoder: Illegal hex characters in escape (%) pattern - " + e.getMessage()); }
                    if (v < 0) throw new IllegalArgumentException("URLDecoder: Illegal hex characters in escape (%) pattern - negative value");
                    bytes[pos++] = (byte) v;
                    i += 3;
                    if (i < n) c = s.charAt(i);
                }
                if (i < n && c == '%') throw new IllegalArgumentException("URLDecoder: Incomplete trailing escape (%) pattern");
                out.append(new String(bytes, 0, pos, enc));
            } else { out.append(c); i++; }
        }
        return out.toString();
    }
}
