package java.nio.file;
public class FileSystemException extends java.io.IOException {
    private final String file;
    public FileSystemException(String f) { super(f); file = f; }
    public FileSystemException(String f, String other, String reason) { super(reason == null ? f : f + ": " + reason); file = f; }
    public String getFile() { return file; }
}
