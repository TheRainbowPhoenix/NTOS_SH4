package java.io;
public class DataOutputStream extends FilterOutputStream implements DataOutput {
    protected int written;
    public DataOutputStream(OutputStream out) { super(out); }
    public void write(int b) throws IOException { out.write(b); written++; }
    public void write(byte[] b, int off, int len) throws IOException { out.write(b, off, len); written += len; }
    public final void writeBoolean(boolean v) throws IOException { write(v ? 1 : 0); }
    public final void writeByte(int v) throws IOException { write(v); }
    public final void writeShort(int v) throws IOException { write((v >>> 8) & 255); write(v & 255); }
    public final void writeChar(int v) throws IOException { write((v >>> 8) & 255); write(v & 255); }
    public final void writeInt(int v) throws IOException { write((v >>> 24) & 255); write((v >>> 16) & 255); write((v >>> 8) & 255); write(v & 255); }
    public final void writeLong(long v) throws IOException { writeInt((int) (v >>> 32)); writeInt((int) v); }
    public final void writeFloat(float v) throws IOException { writeInt(Float.floatToIntBits(v)); }
    public final void writeDouble(double v) throws IOException { writeLong(Double.doubleToLongBits(v)); }
    public final void writeBytes(String s) throws IOException { for (int i = 0; i < s.length(); i++) write((byte) s.charAt(i)); }
    public final void writeChars(String s) throws IOException { for (int i = 0; i < s.length(); i++) writeChar(s.charAt(i)); }
    public final void writeUTF(String s) throws IOException {
        int n = s.length(), len = 0;
        for (int i = 0; i < n; i++) { char c = s.charAt(i); len += c >= 1 && c <= 0x7f ? 1 : (c <= 0x7ff ? 2 : 3); }
        if (len > 65535) throw new UTFDataFormatException("encoded string too long: " + len + " bytes");
        writeShort(len);
        for (int i = 0; i < n; i++) {
            char c = s.charAt(i);
            if (c >= 1 && c <= 0x7f) write(c);
            else if (c <= 0x7ff) { write(0xc0 | (c >> 6)); write(0x80 | (c & 0x3f)); }
            else { write(0xe0 | (c >> 12)); write(0x80 | ((c >> 6) & 0x3f)); write(0x80 | (c & 0x3f)); }
        }
    }
    public final int size() { return written; }
}
