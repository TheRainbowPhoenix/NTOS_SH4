package java.nio.file;

import java.io.File;
import java.util.ArrayList;

final class PathImpl implements Path {
    private final String p;           // with the system's separator, no trailing separator except for a root
    PathImpl(String s) {
        StringBuffer sb = new StringBuffer();
        for (int i = 0; i < s.length(); i++) {
            char c = s.charAt(i);
            if (c == '/') c = '\\';
            if (c == '\\' && sb.length() > 0 && sb.charAt(sb.length() - 1) == '\\') continue;
            sb.append(c);
        }
        if (sb.length() > 1 && sb.charAt(sb.length() - 1) == '\\' && !(sb.length() == 3 && sb.charAt(1) == ':')) sb.setLength(sb.length() - 1);
        p = sb.toString();
    }
    public String toString() { return p; }
    public boolean equals(Object o) { return o instanceof PathImpl && ((PathImpl) o).p.equalsIgnoreCase(p); }
    public int hashCode() { return p.toUpperCase().hashCode(); }
    public int compareTo(Path o) { return p.compareToIgnoreCase(o.toString()); }
    private int rootLen() {
        if (p.length() >= 3 && p.charAt(1) == ':' && p.charAt(2) == '\\') return 3;
        if (p.length() >= 2 && p.charAt(1) == ':') return 2;
        if (p.length() >= 1 && p.charAt(0) == '\\') return 1;
        return 0;
    }
    public boolean isAbsolute() { int r = rootLen(); return r == 1 || r == 3; }
    public Path getRoot() { int r = rootLen(); return r == 0 ? null : new PathImpl(p.substring(0, r)); }
    private String[] names() {
        String rest = p.substring(rootLen());
        if (rest.length() == 0) return new String[0];
        ArrayList l = new ArrayList();
        int s = 0;
        for (int i = 0; i <= rest.length(); i++) if (i == rest.length() || rest.charAt(i) == '\\') { l.add(rest.substring(s, i)); s = i + 1; }
        String[] r = new String[l.size()];
        for (int i = 0; i < r.length; i++) r[i] = (String) l.get(i);
        return r;
    }
    public int getNameCount() { return names().length; }
    public Path getName(int i) { String[] n = names(); if (i < 0 || i >= n.length) throw new IllegalArgumentException(); return new PathImpl(n[i]); }
    public Path getFileName() { String[] n = names(); return n.length == 0 ? null : new PathImpl(n[n.length - 1]); }
    public Path getParent() {
        int i = p.lastIndexOf('\\');
        int r = rootLen();
        if (i < r) return r > 0 && p.length() > r ? new PathImpl(p.substring(0, r)) : null;
        if (i < 0) return null;
        return new PathImpl(p.substring(0, i == 0 ? 1 : i));
    }
    public Path resolve(String o) { return resolve(new PathImpl(o)); }
    public Path resolve(Path o) {
        String s = o.toString();
        if (o.isAbsolute()) return o;
        if (s.length() == 0) return this;
        if (p.length() == 0) return o;
        return new PathImpl(p.endsWith("\\") ? p + s : p + "\\" + s);
    }
    public Path resolveSibling(String o) { Path par = getParent(); return par == null ? new PathImpl(o) : par.resolve(o); }
    public Path normalize() {
        String[] n = names();
        ArrayList out = new ArrayList();
        for (int i = 0; i < n.length; i++) {
            if (n[i].equals(".") || n[i].length() == 0) continue;
            if (n[i].equals("..") && out.size() > 0 && !out.get(out.size() - 1).equals("..")) { out.remove(out.size() - 1); continue; }
            if (n[i].equals("..") && isAbsolute()) continue;
            out.add(n[i]);
        }
        StringBuffer sb = new StringBuffer(p.substring(0, rootLen()));
        for (int i = 0; i < out.size(); i++) { if (i > 0) sb.append('\\'); sb.append((String) out.get(i)); }
        return new PathImpl(sb.toString());
    }
    public Path toAbsolutePath() { return isAbsolute() ? this : new PathImpl(System.getProperty("user.dir", "\\")).resolve(this); }
    public Path relativize(Path other) {
        String[] a = names(), b = ((PathImpl) other).names();
        int i = 0;
        while (i < a.length && i < b.length && a[i].equalsIgnoreCase(b[i])) i++;
        StringBuffer sb = new StringBuffer();
        for (int k = i; k < a.length; k++) { if (sb.length() > 0) sb.append('\\'); sb.append(".."); }
        for (int k = i; k < b.length; k++) { if (sb.length() > 0) sb.append('\\'); sb.append(b[k]); }
        return new PathImpl(sb.toString());
    }
    public boolean startsWith(String s) { String q = new PathImpl(s).p; return p.regionMatches(true, 0, q, 0, q.length()) && (p.length() == q.length() || p.charAt(q.length()) == '\\' || q.endsWith("\\")); }
    public boolean endsWith(String s) { String q = new PathImpl(s).p; return p.length() >= q.length() && p.regionMatches(true, p.length() - q.length(), q, 0, q.length()) && (p.length() == q.length() || p.charAt(p.length() - q.length() - 1) == '\\'); }
    public File toFile() { return new File(p); }
}
