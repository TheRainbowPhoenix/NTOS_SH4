package java.nio.file.attribute;
/** an attribute set at creation time (accepted and ignored here) */
public interface FileAttribute<T> {
    String name();
    T value();
}
