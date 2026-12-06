package java.net;
/**
 * A uniform resource identifier (RFC 2396 as java.net.URI reads it): hierarchical and opaque forms, resolve,
 * relativize, normalize. Components are kept raw; the getters without "Raw" decode %XX as UTF-8.
 */
public final class URI implements Comparable<URI>, java.io.Serializable {
    private String scheme, ssp, authority, userInfo, host, path, query, fragment, string;
    private int port = -1;

    private URI() { }
    public URI(String str) throws URISyntaxException { parse(str); string = str; }
    public URI(String scheme, String userInfo, String host, int port, String path, String query, String fragment) throws URISyntaxException {
        StringBuffer sb = new StringBuffer();
        if (scheme != null) { sb.append(scheme); sb.append(':'); }
        if (host != null) {
            sb.append("//");
            if (userInfo != null) { sb.append(quote(userInfo, "user")); sb.append('@'); }
            sb.append(host);
            if (port != -1) { sb.append(':'); sb.append(port); }
        }
        if (path != null) sb.append(quote(path, "path"));
        if (query != null) { sb.append('?'); sb.append(quote(query, "query")); }
        if (fragment != null) { sb.append('#'); sb.append(quote(fragment, "frag")); }
        String s = sb.toString();
        parse(s); string = s;
    }
    public URI(String scheme, String authority, String path, String query, String fragment) throws URISyntaxException {
        StringBuffer sb = new StringBuffer();
        if (scheme != null) { sb.append(scheme); sb.append(':'); }
        if (authority != null) { sb.append("//"); sb.append(quote(authority, "auth")); }
        if (path != null) sb.append(quote(path, "path"));
        if (query != null) { sb.append('?'); sb.append(quote(query, "query")); }
        if (fragment != null) { sb.append('#'); sb.append(quote(fragment, "frag")); }
        String s = sb.toString();
        parse(s); string = s;
    }
    public URI(String scheme, String host, String path, String fragment) throws URISyntaxException { this(scheme, null, host, -1, path, null, fragment); }
    public URI(String scheme, String ssp, String fragment) throws URISyntaxException {
        StringBuffer sb = new StringBuffer();
        if (scheme != null) { sb.append(scheme); sb.append(':'); }
        if (ssp != null) sb.append(quote(ssp, "ssp"));
        if (fragment != null) { sb.append('#'); sb.append(quote(fragment, "frag")); }
        String s = sb.toString();
        parse(s); string = s;
    }
    public static URI create(String s) {
        try { return new URI(s); } catch (URISyntaxException x) { throw new IllegalArgumentException(x.getMessage(), x); }
    }

    /* ---- character classes (RFC 2396) ---- */
    private static boolean alpha(char c) { return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z'); }
    private static boolean digit(char c) { return c >= '0' && c <= '9'; }
    private static boolean hex(char c) { return digit(c) || (c >= 'a' && c <= 'f') || (c >= 'A' && c <= 'F'); }
    private static boolean unreserved(char c) { return alpha(c) || digit(c) || "-_.!~*'()".indexOf(c) >= 0; }
    private static boolean reserved(char c) { return ";/?:@&=+$,[]".indexOf(c) >= 0; }
    /** a character that may appear unescaped in a component */
    private static boolean legal(char c, String what) {
        if (unreserved(c)) return true;
        if (c == '%') return true;
        if (what.equals("path")) return ";/:@&=+$,".indexOf(c) >= 0;
        if (what.equals("query") || what.equals("frag") || what.equals("ssp")) return reserved(c);
        if (what.equals("auth")) return ";:@&=+$,[]".indexOf(c) >= 0;
        if (what.equals("user")) return ";:&=+$,".indexOf(c) >= 0;
        return false;
    }
    private static final String HEXD = "0123456789ABCDEF";
    /** escape what may not appear in the component; "other" characters (non-ASCII) are escaped as UTF-8 only in the quoting constructors' sense: kept as is */
    private static String quote(String s, String what) {
        StringBuffer sb = null;
        for (int i = 0; i < s.length(); i++) {
            char c = s.charAt(i);
            boolean ok = c >= 128 || legal(c, what) && !(c == '%');
            if (c == '%' && what != null) ok = false;       /* the multi-argument forms quote a literal % */
            if (!ok && c < 128) {
                if (sb == null) { sb = new StringBuffer(); sb.append(s.substring(0, i)); }
                sb.append('%'); sb.append(HEXD.charAt(c >> 4 & 15)); sb.append(HEXD.charAt(c & 15));
            } else if (sb != null) sb.append(c);
        }
        return sb == null ? s : sb.toString();
    }
    private static String decode(String s) {
        if (s == null) return null;
        int n = s.length();
        if (s.indexOf('%') < 0) return s;
        StringBuffer sb = new StringBuffer(n);
        byte[] buf = new byte[n];
        for (int i = 0; i < n;) {
            char c = s.charAt(i);
            if (c != '%') { sb.append(c); i++; continue; }
            int k = 0;
            while (i < n && s.charAt(i) == '%') { buf[k++] = (byte) Integer.parseInt(s.substring(i + 1, i + 3), 16); i += 3; }
            try { sb.append(new String(buf, 0, k, "UTF-8")); } catch (java.io.UnsupportedEncodingException e) { }
        }
        return sb.toString();
    }

    /* ---- parsing ---- */
    private void fail(String input, String reason, int index) throws URISyntaxException { throw new URISyntaxException(input, reason, index); }
    /** the first character that is neither legal nor non-ASCII in [from, to), with %XX checked */
    private void check(String s, int from, int to, String what, String label) throws URISyntaxException {
        for (int i = from; i < to; i++) {
            char c = s.charAt(i);
            if (c == '%') {
                if (i + 2 >= to + 0 && !(i + 2 < to) || !hex(s.charAt(i + 1)) || !hex(s.charAt(i + 2))) fail(s, "Malformed escape pair", i);
                i += 2;
            } else if (c < 128 && !legal(c, what)) fail(s, "Illegal character in " + label, i);
            else if (c < 128 && c <= ' ') fail(s, "Illegal character in " + label, i);
        }
    }
    private void parse(String s) throws URISyntaxException {
        int n = s.length(), p = 0;
        if (n == 0) { path = ""; ssp = ""; return; }
        int hash = s.indexOf('#');
        int end = hash < 0 ? n : hash;
        if (hash >= 0) { check(s, hash + 1, n, "frag", "fragment"); fragment = s.substring(hash + 1); }
        /* scheme */
        int colon = -1;
        for (int i = 0; i < end; i++) {
            char c = s.charAt(i);
            if (c == ':') { colon = i; break; }
            if (c == '/' || c == '?' || c == '#') break;
        }
        if (colon == 0) fail(s, "Expected scheme name", 0);
        if (colon > 0) {
            if (!alpha(s.charAt(0))) fail(s, "Illegal character in scheme name", 0);
            for (int i = 1; i < colon; i++) { char c = s.charAt(i); if (!(alpha(c) || digit(c) || c == '+' || c == '-' || c == '.')) fail(s, "Illegal character in scheme name", i); }
            scheme = s.substring(0, colon);
            p = colon + 1;
            if (p >= end) fail(s, "Expected scheme-specific part", p);
        }
        ssp = s.substring(p, end);
        if (scheme != null && s.charAt(p) != '/') {                 /* opaque */
            check(s, p, end, "ssp", "opaque part");
            return;
        }
        /* hierarchical: //authority path ?query */
        int q = s.indexOf('?', p);
        if (q >= end) q = -1;
        int pend = q < 0 ? end : q;
        if (q >= 0) { check(s, q + 1, end, "query", "query"); query = s.substring(q + 1, end); }
        int ps = p;
        if (s.startsWith("//", p)) {
            int a = p + 2, ae = a;
            while (ae < pend && s.charAt(ae) != '/') ae++;
            if (ae > a) {
                check(s, a, ae, "auth", "authority");
                authority = s.substring(a, ae);
                parseAuthority(authority);
            } else if (ae < pend || ae == pend && false) { authority = null; }
            else if (ae == a && (a == n || a == pend) && scheme != null && pend == a) { fail(s, "Expected authority", a); }
            ps = ae;
        }
        check(s, ps, pend, "path", "path");
        path = s.substring(ps, pend);
    }
    private void parseAuthority(String a) {
        int at = a.indexOf('@');
        String hp = a;
        if (at >= 0) { userInfo = a.substring(0, at); hp = a.substring(at + 1); }
        int colon = hp.lastIndexOf(':');
        String h = hp;
        int prt = -1;
        if (colon >= 0 && hp.indexOf(']') < colon) {
            h = hp.substring(0, colon);
            String ps = hp.substring(colon + 1);
            if (ps.length() > 0) {
                for (int i = 0; i < ps.length(); i++) if (!digit(ps.charAt(i))) { userInfo = null; return; }   /* registry-based */
                prt = Integer.parseInt(ps);
            }
        }
        if (h.length() == 0) { userInfo = null; return; }
        boolean ok = true;
        for (int i = 0; i < h.length(); i++) { char c = h.charAt(i); if (!(alpha(c) || digit(c) || c == '-' || c == '.' || c == '[' || c == ']' || c == ':')) ok = false; }
        if (!ok) { userInfo = null; return; }                         /* registry-based authority */
        host = h; port = prt;
    }

    /* ---- accessors ---- */
    public String getScheme() { return scheme; }
    public boolean isAbsolute() { return scheme != null; }
    public boolean isOpaque() { return path == null; }
    public String getRawSchemeSpecificPart() { return ssp; }
    public String getSchemeSpecificPart() { return decode(ssp); }
    public String getRawAuthority() { return authority; }
    public String getAuthority() { return decode(authority); }
    public String getRawUserInfo() { return userInfo; }
    public String getUserInfo() { return decode(userInfo); }
    public String getHost() { return host; }
    public int getPort() { return port; }
    public String getRawPath() { return path; }
    public String getPath() { return decode(path); }
    public String getRawQuery() { return query; }
    public String getQuery() { return decode(query); }
    public String getRawFragment() { return fragment; }
    public String getFragment() { return decode(fragment); }
    public URI parseServerAuthority() throws URISyntaxException {
        if (authority != null && host == null) throw new URISyntaxException(toString(), "Illegal character in hostname", 0);
        return this;
    }

    /* ---- operations ---- */
    private static String normalizePath(String p) {
        if (p == null || p.length() == 0 || p.indexOf('.') < 0) return p;
        boolean abs = p.charAt(0) == '/';
        String[] seg = split(p);
        String[] out = new String[seg.length];
        int k = 0;
        boolean trailing = p.endsWith("/");
        for (int i = 0; i < seg.length; i++) {
            String s = seg[i];
            boolean last = i == seg.length - 1;
            if (s.length() == 0) continue;
            if (s.equals(".")) { if (last) trailing = true; continue; }
            if (s.equals("..")) {
                if (k > 0 && !out[k - 1].equals("..")) { k--; if (last) trailing = true; }
                else { out[k++] = s; if (last) trailing = false; }
                continue;
            }
            out[k++] = s;
        }
        StringBuffer sb = new StringBuffer();
        if (abs) sb.append('/');
        for (int i = 0; i < k; i++) { if (i > 0) sb.append('/'); sb.append(out[i]); }
        if (trailing && k > 0) sb.append('/');
        else if (trailing && abs && k == 0) { }
        return sb.toString();
    }
    private static String[] split(String p) {
        int n = 1;
        for (int i = 0; i < p.length(); i++) if (p.charAt(i) == '/') n++;
        String[] r = new String[n];
        int k = 0, st = 0;
        for (int i = 0; i <= p.length(); i++) if (i == p.length() || p.charAt(i) == '/') { r[k++] = p.substring(st, i); st = i + 1; }
        return r;
    }
    public URI normalize() {
        if (isOpaque() || path.length() == 0) return this;
        String np = normalizePath(path);
        if (np.equals(path)) return this;
        URI u = copy();
        u.path = np;
        u.string = null;
        u.string = u.build();
        return u;
    }
    private URI copy() {
        URI u = new URI();
        u.scheme = scheme; u.ssp = ssp; u.authority = authority; u.userInfo = userInfo; u.host = host; u.port = port;
        u.path = path; u.query = query; u.fragment = fragment;
        return u;
    }
    private String build() {
        StringBuffer sb = new StringBuffer();
        if (scheme != null) { sb.append(scheme); sb.append(':'); }
        if (isOpaque()) sb.append(ssp);
        else {
            if (authority != null) { sb.append("//"); sb.append(authority); }
            if (path != null) sb.append(path);
            if (query != null) { sb.append('?'); sb.append(query); }
        }
        if (fragment != null) { sb.append('#'); sb.append(fragment); }
        return sb.toString();
    }
    private static String resolvePath(String base, String child) {
        int i = base.lastIndexOf('/');
        String path = "";
        if (child.length() == 0) { if (i >= 0) path = base.substring(0, i + 1); }
        else { StringBuffer sb = new StringBuffer(); if (i >= 0) sb.append(base.substring(0, i + 1)); sb.append(child); path = sb.toString(); }
        return normalizePath(path);
    }
    public URI resolve(String str) { return resolve(create(str)); }
    public URI resolve(URI child) {
        if (child.isOpaque() || isOpaque()) return child;
        if (child.scheme == null && child.authority == null && child.path.length() == 0 && child.fragment != null && child.query == null) {
            if (fragment != null && child.fragment.equals(fragment)) return this;
            URI u = copy();
            u.fragment = child.fragment;
            u.string = u.build();
            return u;
        }
        if (child.scheme != null) return child;
        URI u = new URI();
        u.scheme = scheme;
        u.query = child.query;
        u.fragment = child.fragment;
        if (child.authority == null) {
            u.authority = authority; u.host = host; u.userInfo = userInfo; u.port = port;
            String cp = child.path == null ? "" : child.path;
            if (cp.length() > 0 && cp.charAt(0) == '/') u.path = child.path;
            else u.path = resolvePath(path, cp);
        } else {
            u.authority = child.authority; u.host = child.host; u.userInfo = child.userInfo; u.port = child.port;
            u.path = child.path;
        }
        u.ssp = (u.authority != null ? "//" + u.authority : "") + (u.path == null ? "" : u.path) + (u.query != null ? "?" + u.query : "");
        u.string = u.build();
        return u;
    }
    public URI relativize(URI given) {
        if (given.isOpaque() || isOpaque()) return given;
        if (!eq(scheme, given.scheme) || !eq(authority, given.authority)) return given;
        String bp = normalizePath(path), cp = normalizePath(given.path);
        if (!bp.equals(cp)) {
            if (!bp.endsWith("/")) bp = bp + "/";
            if (!cp.startsWith(bp)) return given;
        }
        URI u = new URI();
        u.path = cp.substring(bp.length());
        u.query = given.query;
        u.fragment = given.fragment;
        u.ssp = u.path + (u.query != null ? "?" + u.query : "");
        u.string = u.build();
        return u;
    }
    private static boolean eq(String a, String b) { return a == null ? b == null : b != null && a.equalsIgnoreCase(b); }
    public URL toURL() throws java.net.MalformedURLException {
        if (!isAbsolute()) throw new IllegalArgumentException("URI is not absolute");
        return new URL(toString());
    }
    public String toString() { if (string == null) string = build(); return string; }
    public String toASCIIString() {
        String s = toString();
        StringBuffer sb = new StringBuffer();
        for (int i = 0; i < s.length(); i++) {
            char c = s.charAt(i);
            if (c < 128) sb.append(c);
            else {
                int j = i + 1;
                if (c >= 0xd800 && c < 0xdc00 && j < s.length()) j++;
                try { byte[] b = s.substring(i, j).getBytes("UTF-8"); for (int k = 0; k < b.length; k++) { sb.append('%'); sb.append(HEXD.charAt(b[k] >> 4 & 15)); sb.append(HEXD.charAt(b[k] & 15)); } }
                catch (java.io.UnsupportedEncodingException e) { }
                i = j - 1;
            }
        }
        return sb.toString();
    }
    public boolean equals(Object ob) {
        if (ob == this) return true;
        if (!(ob instanceof URI)) return false;
        URI that = (URI) ob;
        if (isOpaque() != that.isOpaque()) return false;
        if (!eq(scheme, that.scheme)) return false;
        if (!eqs(fragment, that.fragment)) return false;
        if (isOpaque()) return eqs(ssp, that.ssp);
        if (!eqs(path, that.path) || !eqs(query, that.query)) return false;
        if (authority == that.authority) return true;
        if (host != null) return eqs(userInfo, that.userInfo) && eq(host, that.host) && port == that.port;
        return eqs(authority, that.authority);
    }
    private static boolean eqs(String a, String b) { return a == null ? b == null : a.equals(b); }
    public int hashCode() {
        int h = scheme == null ? 0 : scheme.toLowerCase().hashCode();
        h = h * 31 + (fragment == null ? 0 : fragment.hashCode());
        if (isOpaque()) return h * 31 + (ssp == null ? 0 : ssp.hashCode());
        h = h * 31 + (path == null ? 0 : path.hashCode()) * 7 + (query == null ? 0 : query.hashCode());
        if (host != null) h = h * 31 + host.toLowerCase().hashCode() + port;
        else h = h * 31 + (authority == null ? 0 : authority.hashCode());
        return h;
    }
    public int compareTo(URI that) {
        int c;
        if ((c = cmp(scheme, that.scheme)) != 0) return c;
        if (isOpaque()) {
            if (that.isOpaque()) { if ((c = cmp(ssp, that.ssp)) != 0) return c; return cmp(fragment, that.fragment); }
            return +1;
        } else if (that.isOpaque()) return -1;
        if (host != null && that.host != null) {
            if ((c = cmp(userInfo, that.userInfo)) != 0) return c;
            if ((c = cmp(host, that.host)) != 0) return c;
            if ((c = port - that.port) != 0) return c;
        } else if ((c = cmp(authority, that.authority)) != 0) return c;
        if ((c = cmp(path, that.path)) != 0) return c;
        if ((c = cmp(query, that.query)) != 0) return c;
        return cmp(fragment, that.fragment);
    }
    private static int cmp(String a, String b) {
        if (a == b) return 0;
        if (a != null) { if (b != null) return a.compareToIgnoreCase(b) != 0 && false ? 0 : a.compareTo(b); return +1; }
        return -1;
    }
}
