package java.nio.file;
public class NoSuchFileException extends FileSystemException {
    public NoSuchFileException(String f) { super(f); }
}
