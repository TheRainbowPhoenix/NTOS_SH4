package java.nio;
public class ByteBuffer extends Buffer implements Comparable<ByteBuffer> {
    final byte[] hb; final int offset; boolean ro; boolean big = true;
    ByteBuffer(byte[] a, int off, int cap, int lim, int pos) { super(cap); hb = a; offset = off; limit = lim; position = pos; }
    public static ByteBuffer allocate(int n) { if (n < 0) throw new IllegalArgumentException(); return new ByteBuffer(new byte[n], 0, n, n, 0); }
    public static ByteBuffer allocateDirect(int n) { return allocate(n); }
    public static ByteBuffer wrap(byte[] a) { return new ByteBuffer(a, 0, a.length, a.length, 0); }
    public static ByteBuffer wrap(byte[] a, int off, int len) { if (off < 0 || len < 0 || off + len > a.length) throw new IndexOutOfBoundsException(); return new ByteBuffer(a, 0, a.length, off + len, off); }
    public ByteBuffer slice() { ByteBuffer b = new ByteBuffer(hb, offset + position, remaining(), remaining(), 0); b.ro = ro; return b; }
    public ByteBuffer duplicate() { ByteBuffer b = new ByteBuffer(hb, offset, capacity, limit, position); b.mark = mark; b.ro = ro; b.big = big; return b; }
    public ByteBuffer asReadOnlyBuffer() { ByteBuffer b = duplicate(); b.ro = true; return b; }
    public boolean isReadOnly() { return ro; }
    public boolean hasArray() { return !ro; }
    public boolean isDirect() { return false; }
    public byte[] array() { if (ro) throw new ReadOnlyBufferException(); return hb; }
    public int arrayOffset() { if (ro) throw new ReadOnlyBufferException(); return offset; }
    public ByteOrder order() { return big ? ByteOrder.BIG_ENDIAN : ByteOrder.LITTLE_ENDIAN; }
    public ByteBuffer order(ByteOrder o) { big = o == ByteOrder.BIG_ENDIAN; return this; }
    private void w() { if (ro) throw new ReadOnlyBufferException(); }
    public byte get() { return hb[offset + nextGet()]; }
    public byte get(int i) { return hb[offset + check(i)]; }
    public ByteBuffer get(byte[] d) { return get(d, 0, d.length); }
    public ByteBuffer get(byte[] d, int off, int len) { if (off < 0 || len < 0 || off + len > d.length) throw new IndexOutOfBoundsException(); int p = nextGet(len); System.arraycopy(hb, offset + p, d, off, len); return this; }
    public ByteBuffer put(byte v) { w(); hb[offset + nextPut()] = v; return this; }
    public ByteBuffer put(int i, byte v) { w(); hb[offset + check(i)] = v; return this; }
    public ByteBuffer put(byte[] s) { return put(s, 0, s.length); }
    public ByteBuffer put(byte[] s, int off, int len) { w(); if (off < 0 || len < 0 || off + len > s.length) throw new IndexOutOfBoundsException(); int p = nextPut(len); System.arraycopy(s, off, hb, offset + p, len); return this; }
    public ByteBuffer put(ByteBuffer src) { w(); if (src == this) throw new IllegalArgumentException(); int n = src.remaining(); int p = nextPut(n); int q = src.nextGet(n); System.arraycopy(src.hb, src.offset + q, hb, offset + p, n); return this; }
    public ByteBuffer compact() { w(); int n = remaining(); System.arraycopy(hb, offset + position, hb, offset, n); position = n; limit = capacity; mark = -1; return this; }
    public ByteBuffer clear() { super.clear(); return this; }
    public ByteBuffer flip() { super.flip(); return this; }
    public ByteBuffer rewind() { super.rewind(); return this; }
    public ByteBuffer mark() { super.mark(); return this; }
    public ByteBuffer reset() { super.reset(); return this; }
    public ByteBuffer position(int p) { super.position(p); return this; }
    public ByteBuffer limit(int l) { super.limit(l); return this; }

    private long rd(int p, int n) {
        long v = 0;
        if (big) for (int i = 0; i < n; i++) v = (v << 8) | (hb[offset + p + i] & 0xffL);
        else for (int i = n - 1; i >= 0; i--) v = (v << 8) | (hb[offset + p + i] & 0xffL);
        return v;
    }
    private void wr(int p, int n, long v) {
        w();
        if (big) for (int i = n - 1; i >= 0; i--) { hb[offset + p + i] = (byte) v; v >>= 8; }
        else for (int i = 0; i < n; i++) { hb[offset + p + i] = (byte) v; v >>= 8; }
    }
    public char getChar() { return (char) rd(nextGet(2), 2); }
    public char getChar(int i) { return (char) rd(check(i, 2), 2); }
    public short getShort() { return (short) rd(nextGet(2), 2); }
    public short getShort(int i) { return (short) rd(check(i, 2), 2); }
    public int getInt() { return (int) rd(nextGet(4), 4); }
    public int getInt(int i) { return (int) rd(check(i, 4), 4); }
    public long getLong() { return rd(nextGet(8), 8); }
    public long getLong(int i) { return rd(check(i, 8), 8); }
    public float getFloat() { return Float.intBitsToFloat(getInt()); }
    public float getFloat(int i) { return Float.intBitsToFloat(getInt(i)); }
    public double getDouble() { return Double.longBitsToDouble(getLong()); }
    public double getDouble(int i) { return Double.longBitsToDouble(getLong(i)); }
    public ByteBuffer putChar(char v) { wr(nextPut(2), 2, v); return this; }
    public ByteBuffer putChar(int i, char v) { wr(check(i, 2), 2, v); return this; }
    public ByteBuffer putShort(short v) { wr(nextPut(2), 2, v); return this; }
    public ByteBuffer putShort(int i, short v) { wr(check(i, 2), 2, v); return this; }
    public ByteBuffer putInt(int v) { wr(nextPut(4), 4, v); return this; }
    public ByteBuffer putInt(int i, int v) { wr(check(i, 4), 4, v); return this; }
    public ByteBuffer putLong(long v) { wr(nextPut(8), 8, v); return this; }
    public ByteBuffer putLong(int i, long v) { wr(check(i, 8), 8, v); return this; }
    public ByteBuffer putFloat(float v) { return putInt(Float.floatToIntBits(v)); }
    public ByteBuffer putFloat(int i, float v) { return putInt(i, Float.floatToIntBits(v)); }
    public ByteBuffer putDouble(double v) { return putLong(Double.doubleToLongBits(v)); }
    public ByteBuffer putDouble(int i, double v) { return putLong(i, Double.doubleToLongBits(v)); }

    /** copies (not views) of the remaining bytes as other buffer kinds, in this buffer's byte order */
    public IntBuffer asIntBuffer() { int n = remaining() / 4; int[] a = new int[n]; int p = position; for (int i = 0; i < n; i++) a[i] = getInt(p + i * 4); return IntBuffer.wrap(a); }
    public ShortBuffer asShortBuffer() { int n = remaining() / 2; short[] a = new short[n]; int p = position; for (int i = 0; i < n; i++) a[i] = getShort(p + i * 2); return ShortBuffer.wrap(a); }
    public CharBuffer asCharBuffer() { int n = remaining() / 2; char[] a = new char[n]; int p = position; for (int i = 0; i < n; i++) a[i] = getChar(p + i * 2); return CharBuffer.wrap(a); }
    public LongBuffer asLongBuffer() { int n = remaining() / 8; long[] a = new long[n]; int p = position; for (int i = 0; i < n; i++) a[i] = getLong(p + i * 8); return LongBuffer.wrap(a); }

    public int compareTo(ByteBuffer o) {
        int n = Math.min(remaining(), o.remaining());
        for (int i = 0; i < n; i++) { int c = Byte.compare(get(position + i), o.get(o.position + i)); if (c != 0) return c; }
        return remaining() - o.remaining();
    }
    public boolean equals(Object o) {
        if (!(o instanceof ByteBuffer)) return false;
        ByteBuffer b = (ByteBuffer) o;
        if (remaining() != b.remaining()) return false;
        for (int i = 0; i < remaining(); i++) if (get(position + i) != b.get(b.position + i)) return false;
        return true;
    }
    public int hashCode() { int h = 1; for (int i = limit - 1; i >= position; i--) h = 31 * h + (int) get(i); return h; }
    public String toString() { return "java.nio.ByteBuffer[pos=" + position + " lim=" + limit + " cap=" + capacity + "]"; }
}
