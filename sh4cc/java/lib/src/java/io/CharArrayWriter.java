package java.io;
public class CharArrayWriter extends Writer {
    private StringBuffer buf = new StringBuffer();
    public void write(int c) { buf.append((char) c); }
    public void write(char[] b, int off, int len) { buf.append(b, off, len); }
    public char[] toCharArray() { return buf.toString().toCharArray(); }
    public int size() { return buf.length(); }
    public void reset() { buf.setLength(0); }
    public String toString() { return buf.toString(); }
    public void flush() { }
    public void close() { }
}
