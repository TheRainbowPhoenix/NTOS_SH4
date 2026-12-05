package java.util;
import java.io.*;
public class Scanner implements Iterator<String>, Closeable {
    private Reader in; private int peek = -2; private boolean closed;
    public Scanner(InputStream is) { in = new InputStreamReader(is); }
    public Scanner(String s) { in = new StringReader(s); }
    public Scanner(File f) throws FileNotFoundException { in = new InputStreamReader(new FileInputStream(f)); }
    public Scanner(Reader r) { in = r; }
    private int pk() { if (peek == -2) { try { peek = in.read(); } catch (IOException e) { peek = -1; } } return peek; }
    private int rd() { int c = pk(); peek = -2; return c; }
    private void ws() { while (true) { int c = pk(); if (c < 0 || !(c == ' ' || (c >= 9 && c <= 13))) break; rd(); } }
    private String tok;
    private String token() { if (tok != null) return tok; ws(); if (pk() < 0) return null; StringBuffer sb = new StringBuffer(); while (true) { int c = pk(); if (c < 0 || c == ' ' || (c >= 9 && c <= 13)) break; sb.append((char) rd()); } tok = sb.toString(); return tok; }
    public boolean hasNext() { if (closed) throw new IllegalStateException("Scanner closed"); return token() != null; }
    public String next() { if (closed) throw new IllegalStateException("Scanner closed"); String t = token(); if (t == null) throw new NoSuchElementException(); tok = null; return t; }
    public boolean hasNextInt() { String t = token(); if (t == null) return false; try { Integer.parseInt(t); return true; } catch (NumberFormatException e) { return false; } }
    public boolean hasNextLong() { String t = token(); if (t == null) return false; try { Long.parseLong(t); return true; } catch (NumberFormatException e) { return false; } }
    public boolean hasNextDouble() { String t = token(); if (t == null) return false; try { Double.parseDouble(t); return true; } catch (NumberFormatException e) { return false; } }
    public int nextInt() { String t = token(); if (t == null) throw new NoSuchElementException(); try { int v = Integer.parseInt(t); tok = null; return v; } catch (NumberFormatException e) { throw new InputMismatchException("For input string: \"" + t + "\""); } }
    public long nextLong() { String t = token(); if (t == null) throw new NoSuchElementException(); try { long v = Long.parseLong(t); tok = null; return v; } catch (NumberFormatException e) { throw new InputMismatchException("For input string: \"" + t + "\""); } }
    public double nextDouble() { String t = token(); if (t == null) throw new NoSuchElementException(); try { double v = Double.parseDouble(t); tok = null; return v; } catch (NumberFormatException e) { throw new InputMismatchException("For input string: \"" + t + "\""); } }
    public boolean nextBoolean() { String t = next(); if (t.equalsIgnoreCase("true")) return true; if (t.equalsIgnoreCase("false")) return false; throw new InputMismatchException(t); }
    public boolean hasNextLine() { return tok != null || pk() >= 0; }
    public String nextLine() {
        StringBuffer sb = new StringBuffer(); if (tok != null) { sb.append(tok); tok = null; }
        if (pk() < 0 && sb.length() == 0) throw new NoSuchElementException("No line found");
        while (true) { int c = rd(); if (c < 0 || c == '\n') break; if (c == '\r') { if (pk() == '\n') rd(); break; } sb.append((char) c); }
        return sb.toString();
    }
    public void remove() { throw new UnsupportedOperationException(); }
    public void close() { closed = true; try { in.close(); } catch (IOException e) { } }
}
