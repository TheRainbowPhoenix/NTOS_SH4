package java.util;
public class StringTokenizer {
    private String s, d; private int p;
    public StringTokenizer(String s) { this(s, " \t\n\r\f"); }
    public StringTokenizer(String s, String d) { this.s = s; this.d = d; }
    private void skip() { while (p < s.length() && d.indexOf(s.charAt(p)) >= 0) p++; }
    public boolean hasMoreTokens() { skip(); return p < s.length(); }
    public String nextToken() {
        skip(); if (p >= s.length()) throw new NoSuchElementException();
        int b = p; while (p < s.length() && d.indexOf(s.charAt(p)) < 0) p++;
        return s.substring(b, p);
    }
    public int countTokens() { int save = p, c = 0; while (hasMoreTokens()) { nextToken(); c++; } p = save; return c; }
}
