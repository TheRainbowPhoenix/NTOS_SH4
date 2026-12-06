package java.io;
public class File implements Comparable<File>, Serializable {
    public static final char separatorChar = '/';
    public static final String separator = "/";
    private String path;
    public File(String p) { if (p == null) throw new NullPointerException(); path = p; }
    public File(String parent, String child) { this(parent == null ? child : (parent.endsWith("/") || parent.endsWith("\\") ? parent + child : parent + "/" + child)); }
    public File(File parent, String child) { this(parent == null ? null : parent.path, child); }
    public String getPath() { return path; }
    public String getName() { int i = Math.max(path.lastIndexOf('/'), path.lastIndexOf('\\')); return path.substring(i + 1); }
    public String getParent() { int i = Math.max(path.lastIndexOf('/'), path.lastIndexOf('\\')); return i <= 0 ? null : path.substring(0, i); }
    public File getParentFile() { String p = getParent(); return p == null ? null : new File(p); }
    public String getAbsolutePath() { if (isAbsolute()) return path; String c = Jvm.cwd(); return c.endsWith("/") || c.endsWith("\\") ? c + path : c + "/" + path; }
    public File getAbsoluteFile() { return new File(getAbsolutePath()); }
    public boolean isAbsolute() { return path.startsWith("/") || path.startsWith("\\") || (path.length() > 1 && path.charAt(1) == ':'); }
    public boolean exists() { return Jvm.kind(path) != 0; }
    public boolean isFile() { return Jvm.kind(path) == 1; }
    public boolean isDirectory() { return Jvm.kind(path) == 2; }
    public long length() { return Jvm.length(path); }
    public long lastModified() { return 0L; }
    public boolean canRead() { return exists(); }
    public boolean canWrite() { return exists(); }
    public boolean delete() { return Jvm.delete(path); }
    public boolean mkdir() { return Jvm.mkdir(path); }
    public boolean mkdirs() { if (exists()) return false; File p = getParentFile(); if (p != null && !p.exists()) p.mkdirs(); return mkdir(); }
    public boolean renameTo(File d) { return Jvm.rename(path, d.path); }
    public boolean createNewFile() throws IOException { if (exists()) return false; int fd = Jvm.open(path, 1); if (fd < 0) throw new IOException("No such file or directory"); Jvm.close(fd); return true; }
    public String[] list() { return Jvm.list(path); }
    public File[] listFiles() { String[] n = list(); if (n == null) return null; File[] r = new File[n.length]; for (int i = 0; i < n.length; i++) r[i] = new File(this, n[i]); return r; }
    public int compareTo(File o) { return path.compareTo(o.path); }
    public boolean equals(Object o) { return o instanceof File && ((File) o).path.equals(path); }
    public int hashCode() { return path.hashCode() ^ 1234321; }
    public String toString() { return path; }
    /** file:/abs/path (with a trailing slash for a directory), as the JDK writes it */
    public java.net.URI toURI() {
        try {
            String p = getAbsoluteFile().getPath().replace(separatorChar, '/');
            if (!p.startsWith("/")) p = "/" + p;
            if (!p.endsWith("/") && isDirectory()) p = p + "/";
            if (p.startsWith("//")) p = "//" + p;
            return new java.net.URI("file", null, p, null);
        } catch (java.net.URISyntaxException x) { throw new Error(x); }
    }
    public java.net.URL toURL() throws java.net.MalformedURLException { return toURI().toURL(); }
}
