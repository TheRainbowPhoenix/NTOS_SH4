package java.net;
import java.io.UnsupportedEncodingException;
public class URLEncoder {
    private URLEncoder() { }
    private static final String HEX = "0123456789ABCDEF";
    public static String encode(String s) { try { return encode(s, "UTF-8"); } catch (UnsupportedEncodingException e) { return s; } }
    public static String encode(String s, String enc) throws UnsupportedEncodingException {
        if (enc == null) throw new NullPointerException("charsetName");
        StringBuffer out = new StringBuffer(s.length() + 16);
        int i = 0, n = s.length();
        while (i < n) {
            char c = s.charAt(i);
            if ((c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') || c == '-' || c == '_' || c == '.' || c == '*') { out.append(c); i++; }
            else if (c == ' ') { out.append('+'); i++; }
            else {
                int j = i;
                while (j < n) {
                    char d = s.charAt(j);
                    if ((d >= 'a' && d <= 'z') || (d >= 'A' && d <= 'Z') || (d >= '0' && d <= '9') || d == '-' || d == '_' || d == '.' || d == '*' || d == ' ') break;
                    j++;
                }
                byte[] b = s.substring(i, j).getBytes(enc);
                for (int k = 0; k < b.length; k++) { out.append('%'); out.append(HEX.charAt((b[k] >> 4) & 15)); out.append(HEX.charAt(b[k] & 15)); }
                i = j;
            }
        }
        return out.toString();
    }
}
