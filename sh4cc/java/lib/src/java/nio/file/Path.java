package java.nio.file;
public interface Path extends Comparable<Path> {
    Path getFileName();
    Path getParent();
    Path getRoot();
    boolean isAbsolute();
    Path resolve(String other);
    Path resolve(Path other);
    Path resolveSibling(String other);
    Path relativize(Path other);
    Path normalize();
    Path toAbsolutePath();
    int getNameCount();
    Path getName(int i);
    boolean startsWith(String s);
    boolean endsWith(String s);
    java.io.File toFile();
}
