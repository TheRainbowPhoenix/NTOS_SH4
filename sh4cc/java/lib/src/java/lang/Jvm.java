package java.lang;
/* natives of this VM that the library classes use (bound by vm_lookup_native in jfile.c) */
public final class Jvm {
    private Jvm() { }
    /** a new array of the same class as proto (an Object[] or a subclass array), n elements */
    public static native Object[] newArrayLike(Object[] proto, int n);
    /** mode 0 read, 1 write, 2 append: a file descriptor or -1 */
    public static native int open(String path, int mode);
    public static native int read(int fd, byte[] b, int off, int len);
    public static native void write(int fd, byte[] b, int off, int len);
    public static native void close(int fd);
    public static native void flush(int fd);
    /** 0 missing, 1 file, 2 directory */
    public static native int kind(String path);
    public static native long length(String path);
    public static native boolean delete(String path);
    public static native boolean mkdir(String path);
    public static native boolean rename(String from, String to);
    public static native String[] list(String dir);
    public static native String cwd();
    /** start a program (argv[0] is its path), its output going to outFile when not null; a child handle or -1 */
    public static native int spawn(String[] argv, String outFile);
    /** the exit code of the child, or -2000000 while it still runs and wait is false */
    public static native int pollExit(int h, boolean wait);
    public static native void kill(int h);
    public static native void release(int h);
}
