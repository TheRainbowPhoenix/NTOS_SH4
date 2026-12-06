package java.net;
import java.io.IOException;
import java.io.InputStream;
public abstract class HttpURLConnection extends URLConnection {
    protected String method = "GET";
    protected int responseCode = -1;
    protected String responseMessage = null;
    protected boolean instanceFollowRedirects = true;
    private static boolean followRedirects = true;
    public static final int HTTP_OK = 200, HTTP_CREATED = 201, HTTP_ACCEPTED = 202, HTTP_NOT_AUTHORITATIVE = 203, HTTP_NO_CONTENT = 204,
        HTTP_RESET = 205, HTTP_PARTIAL = 206, HTTP_MULT_CHOICE = 300, HTTP_MOVED_PERM = 301, HTTP_MOVED_TEMP = 302, HTTP_SEE_OTHER = 303,
        HTTP_NOT_MODIFIED = 304, HTTP_USE_PROXY = 305, HTTP_BAD_REQUEST = 400, HTTP_UNAUTHORIZED = 401, HTTP_PAYMENT_REQUIRED = 402,
        HTTP_FORBIDDEN = 403, HTTP_NOT_FOUND = 404, HTTP_BAD_METHOD = 405, HTTP_NOT_ACCEPTABLE = 406, HTTP_PROXY_AUTH = 407,
        HTTP_CLIENT_TIMEOUT = 408, HTTP_CONFLICT = 409, HTTP_GONE = 410, HTTP_LENGTH_REQUIRED = 411, HTTP_PRECON_FAILED = 412,
        HTTP_ENTITY_TOO_LARGE = 413, HTTP_REQ_TOO_LONG = 414, HTTP_UNSUPPORTED_TYPE = 415, HTTP_INTERNAL_ERROR = 500, HTTP_NOT_IMPLEMENTED = 501,
        HTTP_BAD_GATEWAY = 502, HTTP_UNAVAILABLE = 503, HTTP_GATEWAY_TIMEOUT = 504, HTTP_VERSION = 505;
    protected HttpURLConnection(URL u) { super(u); }
    public static void setFollowRedirects(boolean b) { followRedirects = b; }
    public static boolean getFollowRedirects() { return followRedirects; }
    public void setInstanceFollowRedirects(boolean b) { instanceFollowRedirects = b; }
    public boolean getInstanceFollowRedirects() { return instanceFollowRedirects; }
    public void setRequestMethod(String m) throws ProtocolException {
        if (connected) throw new ProtocolException("Can't reset method: already connected");
        String[] ok = { "GET", "POST", "HEAD", "OPTIONS", "PUT", "DELETE", "TRACE" };
        for (int i = 0; i < ok.length; i++) if (ok[i].equals(m)) { method = m; return; }
        throw new ProtocolException("Invalid HTTP method: " + m);
    }
    public String getRequestMethod() { return method; }
    public int getResponseCode() throws IOException { return responseCode; }
    public String getResponseMessage() throws IOException { return responseMessage; }
    public abstract void disconnect();
    public abstract boolean usingProxy();
    public InputStream getErrorStream() { return null; }
}
