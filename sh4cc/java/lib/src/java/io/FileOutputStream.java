package java.io;
public class FileOutputStream extends OutputStream {
    private int fd;
    public FileOutputStream(String name) throws FileNotFoundException { this(name, false); }
    public FileOutputStream(String name, boolean append) throws FileNotFoundException { if (name == null) throw new NullPointerException(); fd = Jvm.open(name, append ? 2 : 1); if (fd < 0) throw new FileNotFoundException(name + " (No such file or directory)"); }
    public FileOutputStream(File f) throws FileNotFoundException { this(f.getPath(), false); }
    public FileOutputStream(File f, boolean append) throws FileNotFoundException { this(f.getPath(), append); }
    public void write(int b) throws IOException { Jvm.write(fd, new byte[] { (byte) b }, 0, 1); }
    public void write(byte[] b, int off, int len) throws IOException { Jvm.write(fd, b, off, len); }
    public void write(byte[] b) throws IOException { Jvm.write(fd, b, 0, b.length); }
    public void flush() throws IOException { Jvm.flush(fd); }
    public void close() throws IOException { Jvm.close(fd); }
}
