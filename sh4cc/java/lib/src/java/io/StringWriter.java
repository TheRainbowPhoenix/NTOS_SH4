package java.io;
public class StringWriter extends Writer {
    private StringBuffer buf = new StringBuffer();
    public StringWriter() { }
    public StringWriter(int n) { }
    public void write(int c) { buf.append((char) c); }
    public void write(char[] b, int off, int len) { buf.append(b, off, len); }
    public void write(String s) { buf.append(s); }
    public void write(String s, int off, int len) { buf.append(s.substring(off, off + len)); }
    public StringWriter append(CharSequence s) { buf.append(String.valueOf(s)); return this; }
    public StringWriter append(char c) { buf.append(c); return this; }
    public StringBuffer getBuffer() { return buf; }
    public String toString() { return buf.toString(); }
    public void flush() { }
    public void close() { }
}
