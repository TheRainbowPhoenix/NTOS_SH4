package java.io;
public abstract class Writer implements Closeable {
    protected Object lock;
    protected Writer() { lock = this; }
    public void write(int c) throws IOException { write(new char[] { (char) c }, 0, 1); }
    public void write(char[] b) throws IOException { write(b, 0, b.length); }
    public abstract void write(char[] b, int off, int len) throws IOException;
    public void write(String s) throws IOException { write(s, 0, s.length()); }
    public void write(String s, int off, int len) throws IOException { char[] c = new char[len]; s.getChars(off, off + len, c, 0); write(c, 0, len); }
    public Writer append(CharSequence s) throws IOException { write(String.valueOf(s)); return this; }
    public Writer append(char c) throws IOException { write(c); return this; }
    public abstract void flush() throws IOException;
    public abstract void close() throws IOException;
}
