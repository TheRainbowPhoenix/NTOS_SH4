package java.net;
import java.io.IOException;
import java.io.InputStream;
/** http, https (syntax only: there is no TLS), ftp, file, jar and mailto URLs; only http and file can be opened. */
public final class URL implements java.io.Serializable {
    private String protocol, host = "", file = "", query, authority, path, userInfo, ref;
    private int port = -1;

    public URL(String spec) throws MalformedURLException { this(null, spec); }
    public URL(String protocol, String host, int port, String file) throws MalformedURLException {
        if (protocol == null) throw new MalformedURLException("unknown protocol: null");
        protocol = protocol.toLowerCase();
        known(protocol);
        this.protocol = protocol;
        if (host != null) {
            if (host.indexOf(':') >= 0 && host.charAt(0) != '[') host = "[" + host + "]";
            this.host = host;
            if (port < -1) throw new MalformedURLException("Invalid port number :" + port);
            this.port = port;
            authority = port == -1 ? host : host + ":" + port;
        }
        int h = file.indexOf('#');
        if (h >= 0) { ref = file.substring(h + 1); file = file.substring(0, h); }
        setFile(file);
    }
    public URL(String protocol, String host, String file) throws MalformedURLException { this(protocol, host, -1, file); }
    public URL(URL context, String spec) throws MalformedURLException {
        if (spec == null) throw new MalformedURLException();
        String s = spec.trim();
        int n = s.length();
        int start = 0;
        while (start < n && s.charAt(start) <= ' ') start++;
        if (s.regionMatches(true, 0, "url:", 0, 4)) s = s.substring(4);
        int hash = s.indexOf('#');
        String fragment = null;
        if (hash >= 0) { fragment = s.substring(hash + 1); s = s.substring(0, hash); }
        int colon = -1;
        for (int i = 0; i < s.length(); i++) {
            char c = s.charAt(i);
            if (c == ':') { colon = i; break; }
            if (!(Character.isLetterOrDigit(c) || c == '+' || c == '-' || c == '.') || (i == 0 && !Character.isLetter(c))) break;
        }
        String rest = s;
        if (colon > 0) {
            protocol = s.substring(0, colon).toLowerCase();
            known(protocol);
            rest = s.substring(colon + 1);
            if (context != null && context.protocol.equals(protocol) && !rest.startsWith("/") && !protocol.equals("mailto")) {
                /* "http:foo" with a context of the same protocol is relative, as in the JDK */
                setFromContext(context, rest);
                ref = fragment;
                return;
            }
        } else {
            if (context == null) throw new MalformedURLException("no protocol: " + spec);
            protocol = context.protocol;
            setFromContext(context, rest);
            if (fragment != null) ref = fragment;
            else if (rest.length() == 0) ref = context.ref;
            return;
        }
        ref = fragment;
        int q = rest.indexOf('?');
        String body = q >= 0 ? rest.substring(0, q) : rest;
        String qs = q >= 0 ? rest.substring(q + 1) : null;
        if (body.startsWith("//")) {
            int e = body.indexOf('/', 2);
            String auth = e < 0 ? body.substring(2) : body.substring(2, e);
            body = e < 0 ? "" : body.substring(e);
            parseAuthority(auth, spec);
        }
        path = body;
        query = qs;
        file = qs == null ? body : body + "?" + qs;
        if (protocol.equals("mailto") || protocol.equals("jar")) { path = rest; file = rest; query = null; }
    }
    private static void known(String p) throws MalformedURLException {
        if (!(p.equals("http") || p.equals("https") || p.equals("ftp") || p.equals("file") || p.equals("jar") || p.equals("mailto")))
            throw new MalformedURLException("unknown protocol: " + p);
    }
    private void parseAuthority(String auth, String spec) throws MalformedURLException {
        authority = auth.length() == 0 ? null : auth;
        String hp = auth;
        int at = auth.lastIndexOf('@');
        if (at >= 0) { userInfo = auth.substring(0, at); hp = auth.substring(at + 1); }
        int colon = hp.lastIndexOf(':');
        if (colon >= 0 && hp.indexOf(']') < colon) {
            String ps = hp.substring(colon + 1);
            hp = hp.substring(0, colon);
            if (ps.length() > 0) {
                try { port = Integer.parseInt(ps); } catch (NumberFormatException e) { throw new MalformedURLException("For input string: \"" + ps + "\""); }
                if (port < 0) throw new MalformedURLException("Invalid port number :" + port);
            }
        }
        host = hp;
    }
    private void setFromContext(URL c, String rest) throws MalformedURLException {
        host = c.host; port = c.port; userInfo = c.userInfo; authority = c.authority;
        int q = rest.indexOf('?');
        String body = q >= 0 ? rest.substring(0, q) : rest;
        String qs = q >= 0 ? rest.substring(q + 1) : null;
        if (rest.startsWith("//")) {
            int e = rest.indexOf('/', 2);
            String auth = e < 0 ? rest.substring(2) : rest.substring(2, e);
            host = ""; port = -1; userInfo = null;
            parseAuthority(auth, rest);
            String r2 = e < 0 ? "" : rest.substring(e);
            int q2 = r2.indexOf('?');
            body = q2 >= 0 ? r2.substring(0, q2) : r2;
            qs = q2 >= 0 ? r2.substring(q2 + 1) : null;
            path = body;
        } else if (body.length() == 0) {
            path = c.path;
            if (qs == null) qs = c.query;
            else { int i = path.lastIndexOf('/'); if (i >= 0) path = path.substring(0, i + 1); }   /* "?q" replaces the last segment, as in the JDK */
        } else if (body.startsWith("/")) path = body;
        else {
            String base = c.path == null ? "" : c.path;
            int i = base.lastIndexOf('/');
            String joined = (i >= 0 ? base.substring(0, i + 1) : "/") + body;
            path = squash(joined);
        }
        query = qs;
        file = qs == null ? path : path + "?" + qs;
    }
    /** remove "." and ".." segments the way the JDK does when it resolves a relative spec */
    private static String squash(String p) {
        String[] seg = new String[p.length() + 2];
        int k = 0, st = 0;
        boolean trailing = false;
        for (int i = 0; i <= p.length(); i++) {
            if (i == p.length() || p.charAt(i) == '/') {
                String s = p.substring(st, i);
                st = i + 1;
                boolean last = i == p.length();
                if (s.length() == 0 && !last && k == 0) continue;
                if (s.equals(".")) { if (last) trailing = true; continue; }
                if (s.equals("..")) { if (k > 0 && !seg[k - 1].equals("..")) k--; else seg[k++] = s; if (last) trailing = true; continue; }
                if (s.length() == 0 && last) { trailing = true; continue; }
                seg[k++] = s;
            }
        }
        StringBuffer sb = new StringBuffer();
        for (int i = 0; i < k; i++) { sb.append('/'); sb.append(seg[i]); }
        if (trailing || k == 0) sb.append('/');
        return sb.toString();
    }
    private void setFile(String f) {
        int q = f.indexOf('?');
        path = q >= 0 ? f.substring(0, q) : f;
        query = q >= 0 ? f.substring(q + 1) : null;
        file = f;
    }

    public String getProtocol() { return protocol; }
    public String getHost() { return host; }
    public int getPort() { return port; }
    public int getDefaultPort() {
        if (protocol.equals("http")) return 80;
        if (protocol.equals("https")) return 443;
        if (protocol.equals("ftp")) return 21;
        return -1;
    }
    public String getFile() { return file; }
    public String getPath() { return path; }
    public String getQuery() { return query; }
    public String getRef() { return ref; }
    public String getAuthority() { return authority; }
    public String getUserInfo() { return userInfo; }
    public String toExternalForm() {
        StringBuffer sb = new StringBuffer();
        sb.append(protocol);
        sb.append(':');
        if (authority != null && authority.length() > 0) { sb.append("//"); sb.append(authority); }
        if (file != null) sb.append(file);
        if (ref != null) { sb.append('#'); sb.append(ref); }
        return sb.toString();
    }
    public String toString() { return toExternalForm(); }
    public URI toURI() throws URISyntaxException { return new URI(toString()); }
    public boolean sameFile(URL o) {
        return protocol.equals(o.protocol) && host.equalsIgnoreCase(o.host) && (port == -1 ? getDefaultPort() : port) == (o.port == -1 ? o.getDefaultPort() : o.port) && file.equals(o.file);
    }
    public boolean equals(Object o) { return o instanceof URL && sameFile((URL) o) && (ref == null ? ((URL) o).ref == null : ref.equals(((URL) o).ref)); }
    public int hashCode() { return protocol.hashCode() + host.toLowerCase().hashCode() + (port == -1 ? getDefaultPort() : port) + file.hashCode() + (ref == null ? 0 : ref.hashCode()); }
    public URLConnection openConnection() throws IOException {
        if (protocol.equals("http") || protocol.equals("https")) return new HttpImpl(this);
        if (protocol.equals("file")) return new FileUrlConn(this);
        throw new UnknownServiceException("protocol doesn't support input: " + protocol);
    }
    public final InputStream openStream() throws IOException { return openConnection().getInputStream(); }
    public final Object getContent() throws IOException { return openStream(); }
}
