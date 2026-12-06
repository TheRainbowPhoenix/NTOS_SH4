package java.nio.file;
public final class Paths {
    private Paths() { }
    public static Path get(String first, String... more) {
        Path p = new PathImpl(first);
        for (int i = 0; i < more.length; i++) p = p.resolve(more[i]);
        return p;
    }
}
