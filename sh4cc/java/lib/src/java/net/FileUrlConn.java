package java.net;
import java.io.File;
import java.io.FileInputStream;
import java.io.FileNotFoundException;
import java.io.IOException;
import java.io.InputStream;
/** file: URLs */
class FileUrlConn extends URLConnection {
    private File f;
    FileUrlConn(URL u) { super(u); String p = u.getPath(); try { p = URLDecoder.decode(p, "UTF-8"); } catch (java.io.UnsupportedEncodingException e) { } f = new File(p); }
    public void connect() throws IOException {
        if (connected) return;
        if (!f.exists()) throw new FileNotFoundException(f.getPath() + " (No such file or directory)");
        connected = true;
    }
    public InputStream getInputStream() throws IOException { connect(); return new FileInputStream(f); }
    public String getHeaderField(String name) {
        try { connect(); } catch (IOException e) { return null; }
        if (name == null) return null;
        if (name.equalsIgnoreCase("content-length")) return "" + f.length();
        if (name.equalsIgnoreCase("content-type")) {
            String n = f.getName().toLowerCase();
            return n.endsWith(".txt") || n.endsWith(".java") || n.endsWith(".c") || n.endsWith(".h") ? "text/plain" : n.endsWith(".html") || n.endsWith(".htm") ? "text/html" : "content/unknown";
        }
        return null;
    }
    public long getContentLengthLong() { try { connect(); } catch (IOException e) { return -1; } return f.length(); }
}
