package java.io;
public class DataInputStream extends FilterInputStream implements DataInput {
    public DataInputStream(InputStream in) { super(in); }
    private int rd() throws IOException { int c = in.read(); if (c < 0) throw new EOFException(); return c; }
    public final void readFully(byte[] b) throws IOException { readFully(b, 0, b.length); }
    public final void readFully(byte[] b, int off, int len) throws IOException { int n = 0; while (n < len) { int r = in.read(b, off + n, len - n); if (r < 0) throw new EOFException(); n += r; } }
    public final int skipBytes(int n) throws IOException { int k = 0; while (k < n && in.read() >= 0) k++; return k; }
    public final boolean readBoolean() throws IOException { return rd() != 0; }
    public final byte readByte() throws IOException { return (byte) rd(); }
    public final int readUnsignedByte() throws IOException { return rd(); }
    public final short readShort() throws IOException { int a = rd(), b = rd(); return (short) ((a << 8) | b); }
    public final int readUnsignedShort() throws IOException { int a = rd(), b = rd(); return (a << 8) | b; }
    public final char readChar() throws IOException { int a = rd(), b = rd(); return (char) ((a << 8) | b); }
    public final int readInt() throws IOException { int a = rd(), b = rd(), c = rd(), d = rd(); return (a << 24) | (b << 16) | (c << 8) | d; }
    public final long readLong() throws IOException { return ((long) readInt() << 32) | (readInt() & 0xffffffffL); }
    public final float readFloat() throws IOException { return Float.intBitsToFloat(readInt()); }
    public final double readDouble() throws IOException { return Double.longBitsToDouble(readLong()); }
    public final String readUTF() throws IOException {
        int n = readUnsignedShort(); StringBuffer sb = new StringBuffer();
        for (int i = 0; i < n; ) {
            int c = rd(); i++;
            if (c < 0x80) sb.append((char) c);
            else if ((c >> 5) == 6) { int d = rd(); i++; sb.append((char) (((c & 0x1f) << 6) | (d & 0x3f))); }
            else { int d = rd(), e = rd(); i += 2; sb.append((char) (((c & 0x0f) << 12) | ((d & 0x3f) << 6) | (e & 0x3f))); }
        }
        return sb.toString();
    }
}
