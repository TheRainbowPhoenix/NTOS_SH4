package java.nio.charset;
public class UnsupportedCharsetException extends IllegalArgumentException {
    private final String name;
    public UnsupportedCharsetException(String n) { super(String.valueOf(n)); name = n; }
    public String getCharsetName() { return name; }
}
