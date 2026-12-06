package java.net;
import java.io.BufferedInputStream;
import java.io.ByteArrayOutputStream;
import java.io.FileNotFoundException;
import java.io.IOException;
import java.io.InputStream;
import java.io.OutputStream;
import java.util.ArrayList;
import java.util.LinkedHashMap;
import java.util.List;
import java.util.Map;
/** HTTP/1.1 over a Socket, one request per connection ("Connection: close"); follows up to 5 redirects; no TLS, no proxies. */
class HttpImpl extends HttpURLConnection {
    private Socket sock;
    private InputStream rawIn, body, err;
    private ByteArrayOutputStream out;
    private boolean done;
    private URL cur;
    private ArrayList<String> hn = new ArrayList<String>(), hv = new ArrayList<String>();

    HttpImpl(URL u) { super(u); cur = u; }
    public void connect() throws IOException {
        if (connected) return;
        open(cur);
        connected = true;
    }
    private void open(URL u) throws IOException {
        if (u.getProtocol().equals("https")) throw new IOException("https is not supported: this runtime has no TLS");
        String h = u.getHost();
        if (h == null || h.length() == 0) throw new UnknownHostException("no host in " + u);
        int p = u.getPort() == -1 ? 80 : u.getPort();
        Socket s = new Socket();
        s.connect(new InetSocketAddress(InetAddress.getByName(h), p), connectTimeout);
        s.setSoTimeout(readTimeout);
        sock = s;
        rawIn = new BufferedInputStream(s.getInputStream(), 1024);
    }
    private static byte[] ascii(String s) { try { return s.getBytes("ISO-8859-1"); } catch (java.io.UnsupportedEncodingException e) { return s.getBytes(); } }
    private boolean has(String name) { return getRequestProperty(name) != null; }
    private void request() throws IOException {
        if (done) return;
        connect();
        for (int hops = 0; ; hops++) {
            StringBuffer sb = new StringBuffer();
            String file = cur.getFile();
            sb.append(method); sb.append(' '); sb.append(file.length() == 0 ? "/" : file); sb.append(" HTTP/1.1\r\n");
            int port = cur.getPort();
            sb.append("Host: "); sb.append(cur.getHost());
            if (port != -1 && port != 80) { sb.append(':'); sb.append(port); }
            sb.append("\r\n");
            if (!has("User-Agent")) sb.append("User-Agent: Java/1.8 (Neptune)\r\n");
            if (!has("Accept")) sb.append("Accept: */*\r\n");
            sb.append("Connection: close\r\n");
            for (int i = 0; i < reqNames.size(); i++) { sb.append(reqNames.get(i)); sb.append(": "); sb.append(reqValues.get(i)); sb.append("\r\n"); }
            byte[] data = out == null ? null : out.toByteArray();
            if (data != null) {
                if (!has("Content-Type")) sb.append("Content-Type: application/x-www-form-urlencoded\r\n");
                sb.append("Content-Length: "); sb.append(data.length); sb.append("\r\n");
            }
            sb.append("\r\n");
            OutputStream o = sock.getOutputStream();
            o.write(ascii(sb.toString()));
            if (data != null) o.write(data);
            o.flush();
            readHead();
            int c = responseCode;
            String loc = field("location");
            if (instanceFollowRedirects && loc != null && hops < 5 && (c == 301 || c == 302 || c == 303 || c == 307 || c == 308)
                && (method.equals("GET") || method.equals("HEAD") || c == 303)) {
                try { sock.close(); } catch (IOException e) { }
                cur = new URL(cur, loc);
                if (c == 303) { method = "GET"; out = null; }
                open(cur);
                continue;
            }
            break;
        }
        InputStream b;
        String te = field("transfer-encoding");
        String cl = field("content-length");
        int c = responseCode;
        if (method.equals("HEAD") || c == 204 || c == 304 || (c >= 100 && c < 200)) b = new HttpBody(rawIn, 0, false);
        else if (te != null && te.toLowerCase().indexOf("chunked") >= 0) b = new HttpBody(rawIn, 0, true);
        else if (cl != null) { long n; try { n = Long.parseLong(cl.trim()); } catch (NumberFormatException e) { n = -1; } b = new HttpBody(rawIn, n, false); }
        else b = new HttpBody(rawIn, -1, false);
        if (c >= 400) err = b; else body = b;
        done = true;
    }
    private void readHead() throws IOException {
        hn.clear(); hv.clear();
        String line = HttpBody.readLine(rawIn);
        if (line == null) throw new IOException("Unexpected end of file from server");
        if (!line.startsWith("HTTP/")) throw new IOException("Invalid Http response");
        hn.add(null); hv.add(line);
        int sp = line.indexOf(' ');
        if (sp < 0) throw new IOException("Invalid Http response");
        int sp2 = line.indexOf(' ', sp + 1);
        try { responseCode = Integer.parseInt(sp2 < 0 ? line.substring(sp + 1) : line.substring(sp + 1, sp2)); }
        catch (NumberFormatException e) { throw new IOException("Invalid Http response"); }
        responseMessage = sp2 < 0 ? "" : line.substring(sp2 + 1);
        for (;;) {
            String l = HttpBody.readLine(rawIn);
            if (l == null || l.length() == 0) break;
            int colon = l.indexOf(':');
            if (colon <= 0) continue;
            hn.add(l.substring(0, colon).trim()); hv.add(l.substring(colon + 1).trim());
        }
    }
    private String field(String name) {
        for (int i = hn.size() - 1; i >= 1; i--) if (hn.get(i).equalsIgnoreCase(name)) return hv.get(i);
        return null;
    }
    public InputStream getInputStream() throws IOException {
        if (!doInput) throw new ProtocolException("Cannot read from URLConnection if doInput=false (call setDoInput(true))");
        request();
        if (responseCode >= 400) {
            if (responseCode == 404 || responseCode == 410) throw new FileNotFoundException(url.toString());
            throw new IOException("Server returned HTTP response code: " + responseCode + " for URL: " + url);
        }
        return body;
    }
    public InputStream getErrorStream() { return connected && done && responseCode >= 400 ? err : null; }
    public OutputStream getOutputStream() throws IOException {
        if (!doOutput) throw new ProtocolException("cannot write to a URLConnection if doOutput=false - call setDoOutput(true)");
        if (done) throw new ProtocolException("Cannot write output after reading input.");
        if (method.equals("GET")) method = "POST";
        if (out == null) out = new ByteArrayOutputStream();
        return out;
    }
    public int getResponseCode() throws IOException { request(); return responseCode; }
    public String getResponseMessage() throws IOException { request(); return responseMessage; }
    public String getHeaderField(String name) {
        try { request(); } catch (IOException e) { return null; }
        return name == null ? hv.get(0) : field(name);
    }
    public String getHeaderField(int n) {
        try { request(); } catch (IOException e) { return null; }
        return n >= 0 && n < hn.size() ? hv.get(n) : null;
    }
    public String getHeaderFieldKey(int n) {
        try { request(); } catch (IOException e) { return null; }
        return n >= 1 && n < hn.size() ? hn.get(n) : null;
    }
    public Map<String, List<String>> getHeaderFields() {
        try { request(); } catch (IOException e) { return new LinkedHashMap<String, List<String>>(); }
        LinkedHashMap<String, List<String>> m = new LinkedHashMap<String, List<String>>();
        for (int i = 0; i < hn.size(); i++) {
            String k = hn.get(i);
            List<String> l = m.get(k);
            if (l == null) { l = new ArrayList<String>(); m.put(k, l); }
            l.add(hv.get(i));
        }
        return m;
    }
    public void disconnect() { if (sock != null) { try { sock.close(); } catch (IOException e) { } } }
    public boolean usingProxy() { return false; }
}
