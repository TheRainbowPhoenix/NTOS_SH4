package java.nio;
public final class ByteOrder {
    private final String name;
    private ByteOrder(String n) { name = n; }
    public static final ByteOrder BIG_ENDIAN = new ByteOrder("BIG_ENDIAN");
    public static final ByteOrder LITTLE_ENDIAN = new ByteOrder("LITTLE_ENDIAN");
    public static ByteOrder nativeOrder() { return BIG_ENDIAN; }
    public String toString() { return name; }
}
