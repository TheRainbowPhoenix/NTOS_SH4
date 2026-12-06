package java.nio.file;

import java.io.*;
import java.nio.charset.Charset;
import java.util.ArrayList;
import java.util.List;
import java.nio.file.attribute.FileAttribute;

public final class Files {
    private Files() { }
    private static boolean has(OpenOption[] o, OpenOption x) { if (o != null) for (int i = 0; i < o.length; i++) if (o[i] == x) return true; return false; }
    private static boolean has(CopyOption[] o, CopyOption x) { if (o != null) for (int i = 0; i < o.length; i++) if (o[i] == x) return true; return false; }
    private static File f(Path p) { return p.toFile(); }

    public static boolean exists(Path p, LinkOption... o) { return f(p).exists(); }
    public static boolean notExists(Path p, LinkOption... o) { return !f(p).exists(); }
    public static boolean isDirectory(Path p, LinkOption... o) { return f(p).isDirectory(); }
    public static boolean isRegularFile(Path p, LinkOption... o) { return f(p).isFile(); }
    public static boolean isReadable(Path p) { return f(p).exists(); }
    public static boolean isWritable(Path p) { return f(p).exists(); }
    public static long size(Path p) throws IOException { if (!f(p).exists()) throw new NoSuchFileException(p.toString()); return f(p).length(); }
    public static boolean isSameFile(Path a, Path b) { return a.toAbsolutePath().normalize().equals(b.toAbsolutePath().normalize()); }

    public static Path createFile(Path p, FileAttribute<?>... a) throws IOException {
        if (f(p).exists()) throw new FileAlreadyExistsException(p.toString());
        new FileOutputStream(f(p)).close();
        return p;
    }
    public static Path createDirectory(Path p, FileAttribute<?>... a) throws IOException {
        if (f(p).exists()) throw new FileAlreadyExistsException(p.toString());
        if (!f(p).mkdir()) throw new NoSuchFileException(p.toString());
        return p;
    }
    public static Path createDirectories(Path p, FileAttribute<?>... a) throws IOException {
        if (f(p).isDirectory()) return p;
        Path par = p.getParent();
        if (par != null && !f(par).exists()) createDirectories(par);
        if (!f(p).mkdir() && !f(p).isDirectory()) throw new FileSystemException(p.toString(), null, "cannot create directory");
        return p;
    }
    public static Path createTempFile(String prefix, String suffix, FileAttribute<?>... a) throws IOException {
        for (int i = 0; i < 9999; i++) {
            String n = (prefix == null ? "" : prefix) + (i + 1000) + (suffix == null ? ".tmp" : suffix);
            File t = new File(n);
            if (!t.exists()) { new FileOutputStream(t).close(); return new PathImpl(n); }
        }
        throw new IOException("no temporary name left");
    }
    public static void delete(Path p) throws IOException {
        if (!f(p).exists()) throw new NoSuchFileException(p.toString());
        if (f(p).isDirectory() && f(p).list() != null && f(p).list().length > 0) throw new DirectoryNotEmptyException(p.toString());
        if (!f(p).delete()) throw new FileSystemException(p.toString(), null, "cannot delete");
    }
    public static boolean deleteIfExists(Path p) throws IOException { if (!f(p).exists()) return false; delete(p); return true; }

    public static byte[] readAllBytes(Path p) throws IOException {
        if (!f(p).exists()) throw new NoSuchFileException(p.toString());
        InputStream in = new FileInputStream(f(p));
        try {
            ByteArrayOutputStream o = new ByteArrayOutputStream();
            byte[] b = new byte[1024];
            int n;
            while ((n = in.read(b, 0, b.length)) > 0) o.write(b, 0, n);
            return o.toByteArray();
        } finally { in.close(); }
    }
    public static Path write(Path p, byte[] data, OpenOption... opts) throws IOException {
        if (has(opts, StandardOpenOption.CREATE_NEW) && f(p).exists()) throw new FileAlreadyExistsException(p.toString());
        OutputStream o = new FileOutputStream(f(p).getPath(), has(opts, StandardOpenOption.APPEND));
        try { o.write(data, 0, data.length); } finally { o.close(); }
        return p;
    }
    public static String readString(Path p) throws IOException { return readString(p, Charset.UTF_8); }
    public static String readString(Path p, Charset cs) throws IOException { byte[] b = readAllBytes(p); return Charset.decodeStr(b, 0, b.length, cs); }
    public static Path writeString(Path p, CharSequence s, OpenOption... opts) throws IOException { return write(p, Charset.encodeStr(s.toString(), Charset.UTF_8), opts); }
    public static Path writeString(Path p, CharSequence s, Charset cs, OpenOption... opts) throws IOException { return write(p, Charset.encodeStr(s.toString(), cs), opts); }
    public static List<String> readAllLines(Path p) throws IOException { return readAllLines(p, Charset.UTF_8); }
    public static List<String> readAllLines(Path p, Charset cs) throws IOException {
        String s = readString(p, cs);
        ArrayList<String> l = new ArrayList<String>();
        int st = 0;
        for (int i = 0; i < s.length(); i++) {
            char c = s.charAt(i);
            if (c == '\n' || c == '\r') { l.add(s.substring(st, i)); if (c == '\r' && i + 1 < s.length() && s.charAt(i + 1) == '\n') i++; st = i + 1; }
        }
        if (st < s.length()) l.add(s.substring(st));
        return l;
    }
    public static Path write(Path p, Iterable<? extends CharSequence> lines, OpenOption... opts) throws IOException {
        StringBuffer sb = new StringBuffer();
        for (CharSequence c : lines) { sb.append(c.toString()); sb.append('\n'); }
        return write(p, Charset.encodeStr(sb.toString(), Charset.UTF_8), opts);
    }
    public static BufferedReader newBufferedReader(Path p) throws IOException { return new BufferedReader(new InputStreamReader(newInputStream(p))); }
    public static BufferedWriter newBufferedWriter(Path p, OpenOption... opts) throws IOException { return new BufferedWriter(new OutputStreamWriter(newOutputStream(p, opts))); }
    public static InputStream newInputStream(Path p) throws IOException { if (!f(p).exists()) throw new NoSuchFileException(p.toString()); return new FileInputStream(f(p)); }
    public static OutputStream newOutputStream(Path p, OpenOption... opts) throws IOException { return new FileOutputStream(f(p).getPath(), has(opts, StandardOpenOption.APPEND)); }
    public static Path copy(Path a, Path b, CopyOption... opts) throws IOException {
        if (f(b).exists() && !has(opts, StandardCopyOption.REPLACE_EXISTING)) throw new FileAlreadyExistsException(b.toString());
        write(b, readAllBytes(a));
        return b;
    }
    public static Path move(Path a, Path b, CopyOption... opts) throws IOException {
        if (!f(a).exists()) throw new NoSuchFileException(a.toString());
        if (f(b).exists()) { if (!has(opts, StandardCopyOption.REPLACE_EXISTING)) throw new FileAlreadyExistsException(b.toString()); f(b).delete(); }
        if (!f(a).renameTo(f(b))) { copy(a, b, StandardCopyOption.REPLACE_EXISTING); f(a).delete(); }
        return b;
    }
    /** the entries of a directory (a List here: this library has no streams) */
    public static List<Path> list(Path dir) throws IOException {
        String[] n = f(dir).list();
        if (n == null) throw new NoSuchFileException(dir.toString());
        ArrayList<Path> l = new ArrayList<Path>();
        for (int i = 0; i < n.length; i++) l.add(dir.resolve(n[i]));
        return l;
    }
}
