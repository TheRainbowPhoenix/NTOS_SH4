package java.io;
public class FileInputStream extends InputStream {
    private int fd;
    public FileInputStream(String name) throws FileNotFoundException { if (name == null) throw new NullPointerException(); fd = Jvm.open(name, 0); if (fd < 0) throw new FileNotFoundException(name + (Jvm.kind(name) == 2 ? " (Is a directory)" : " (No such file or directory)")); }
    public FileInputStream(File f) throws FileNotFoundException { this(f.getPath()); }
    public int read() throws IOException { byte[] b = new byte[1]; int n = Jvm.read(fd, b, 0, 1); return n <= 0 ? -1 : (b[0] & 0xff); }
    public int read(byte[] b, int off, int len) throws IOException { return Jvm.read(fd, b, off, len); }
    public int read(byte[] b) throws IOException { return Jvm.read(fd, b, 0, b.length); }
    public void close() throws IOException { Jvm.close(fd); }
}
