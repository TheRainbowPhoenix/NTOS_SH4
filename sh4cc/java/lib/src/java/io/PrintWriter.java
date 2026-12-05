package java.io;
public class PrintWriter extends Writer {
    protected Writer out; private boolean autoFlush, err;
    public PrintWriter(Writer w) { out = w; }
    public PrintWriter(Writer w, boolean af) { out = w; autoFlush = af; }
    public PrintWriter(OutputStream o) { this(o, false); }
    public PrintWriter(OutputStream o, boolean af) { out = new BufferedWriter(new OutputStreamWriter(o)); autoFlush = af; }
    public PrintWriter(String file) throws FileNotFoundException { this(new FileOutputStream(file), false); }
    public PrintWriter(File file) throws FileNotFoundException { this(new FileOutputStream(file), false); }
    public void write(int c) { try { out.write(c); } catch (IOException e) { err = true; } }
    public void write(char[] b, int off, int len) { try { out.write(b, off, len); } catch (IOException e) { err = true; } }
    public void write(String s) { try { out.write(s); } catch (IOException e) { err = true; } }
    public void write(String s, int off, int len) { try { out.write(s, off, len); } catch (IOException e) { err = true; } }
    public void flush() { try { out.flush(); } catch (IOException e) { err = true; } }
    public void close() { try { out.close(); } catch (IOException e) { err = true; } }
    public boolean checkError() { flush(); return err; }
    public void print(String s) { write(String.valueOf(s)); }
    public void print(Object o) { write(String.valueOf(o)); }
    public void print(char c) { write(c); }
    public void print(char[] c) { write(c, 0, c.length); }
    public void print(int i) { write(String.valueOf(i)); }
    public void print(long l) { write(String.valueOf(l)); }
    public void print(float f) { write(String.valueOf(f)); }
    public void print(double d) { write(String.valueOf(d)); }
    public void print(boolean b) { write(b ? "true" : "false"); }
    public void println() { write('\n'); if (autoFlush) flush(); }
    public void println(String s) { print(s); println(); }
    public void println(Object o) { print(o); println(); }
    public void println(char c) { print(c); println(); }
    public void println(char[] c) { print(c); println(); }
    public void println(int i) { print(i); println(); }
    public void println(long l) { print(l); println(); }
    public void println(float f) { print(f); println(); }
    public void println(double d) { print(d); println(); }
    public void println(boolean b) { print(b); println(); }
    public PrintWriter append(CharSequence s) { write(String.valueOf(s)); return this; }
    public PrintWriter append(char c) { write(c); return this; }
}
