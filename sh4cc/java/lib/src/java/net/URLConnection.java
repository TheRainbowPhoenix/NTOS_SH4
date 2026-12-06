package java.net;
import java.io.IOException;
import java.io.InputStream;
import java.io.OutputStream;
import java.util.ArrayList;
import java.util.LinkedHashMap;
import java.util.List;
import java.util.Map;
public abstract class URLConnection {
    protected URL url;
    protected boolean doInput = true, doOutput = false, connected = false, useCaches = true, allowUserInteraction = false;
    protected long ifModifiedSince = 0;
    int connectTimeout, readTimeout;
    ArrayList<String> reqNames = new ArrayList<String>(), reqValues = new ArrayList<String>();
    protected URLConnection(URL url) { this.url = url; }
    public abstract void connect() throws IOException;
    public URL getURL() { return url; }
    public void setConnectTimeout(int ms) { if (ms < 0) throw new IllegalArgumentException("timeout can not be negative"); connectTimeout = ms; }
    public int getConnectTimeout() { return connectTimeout; }
    public void setReadTimeout(int ms) { if (ms < 0) throw new IllegalArgumentException("timeout can not be negative"); readTimeout = ms; }
    public int getReadTimeout() { return readTimeout; }
    public void setDoInput(boolean b) { if (connected) throw new IllegalStateException("Already connected"); doInput = b; }
    public boolean getDoInput() { return doInput; }
    public void setDoOutput(boolean b) { if (connected) throw new IllegalStateException("Already connected"); doOutput = b; }
    public boolean getDoOutput() { return doOutput; }
    public void setUseCaches(boolean b) { useCaches = b; }
    public boolean getUseCaches() { return useCaches; }
    public void setAllowUserInteraction(boolean b) { allowUserInteraction = b; }
    public boolean getAllowUserInteraction() { return allowUserInteraction; }
    public void setIfModifiedSince(long t) { ifModifiedSince = t; }
    public long getIfModifiedSince() { return ifModifiedSince; }
    public void setRequestProperty(String key, String value) {
        if (connected) throw new IllegalStateException("Already connected");
        if (key == null) throw new NullPointerException("key is null");
        for (int i = 0; i < reqNames.size(); i++) if (reqNames.get(i).equalsIgnoreCase(key)) { reqValues.set(i, value); return; }
        reqNames.add(key); reqValues.add(value);
    }
    public void addRequestProperty(String key, String value) {
        if (connected) throw new IllegalStateException("Already connected");
        if (key == null) throw new NullPointerException("key is null");
        for (int i = 0; i < reqNames.size(); i++) if (reqNames.get(i).equalsIgnoreCase(key)) { reqValues.set(i, reqValues.get(i) + "," + value); return; }
        reqNames.add(key); reqValues.add(value);
    }
    public String getRequestProperty(String key) {
        for (int i = 0; i < reqNames.size(); i++) if (reqNames.get(i).equalsIgnoreCase(key)) return reqValues.get(i);
        return null;
    }
    public Map<String, List<String>> getRequestProperties() {
        LinkedHashMap<String, List<String>> m = new LinkedHashMap<String, List<String>>();
        for (int i = 0; i < reqNames.size(); i++) { ArrayList<String> l = new ArrayList<String>(); l.add(reqValues.get(i)); m.put(reqNames.get(i), l); }
        return m;
    }
    public InputStream getInputStream() throws IOException { throw new UnknownServiceException("protocol doesn't support input"); }
    public OutputStream getOutputStream() throws IOException { throw new UnknownServiceException("protocol doesn't support output"); }
    public String getHeaderField(String name) { return null; }
    public String getHeaderField(int n) { return null; }
    public String getHeaderFieldKey(int n) { return null; }
    public Map<String, List<String>> getHeaderFields() { return new LinkedHashMap<String, List<String>>(); }
    public int getHeaderFieldInt(String name, int def) {
        try { return Integer.parseInt(getHeaderField(name)); } catch (Exception e) { return def; }
    }
    public long getHeaderFieldLong(String name, long def) {
        try { return Long.parseLong(getHeaderField(name)); } catch (Exception e) { return def; }
    }
    public String getContentType() { return getHeaderField("content-type"); }
    public String getContentEncoding() { return getHeaderField("content-encoding"); }
    public int getContentLength() { long l = getContentLengthLong(); return l > Integer.MAX_VALUE ? -1 : (int) l; }
    public long getContentLengthLong() { return getHeaderFieldLong("content-length", -1); }
    public long getLastModified() { return 0; }
    public long getDate() { return 0; }
    public String toString() { return getClass().getName() + ":" + url; }
}
