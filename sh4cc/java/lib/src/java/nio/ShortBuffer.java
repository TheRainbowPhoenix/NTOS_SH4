package java.nio;
public class ShortBuffer extends Buffer implements Comparable<ShortBuffer> {
    final short[] hb; final int offset; boolean ro;
    ShortBuffer(short[] a, int off, int cap, int lim, int pos) { super(cap); hb = a; offset = off; limit = lim; position = pos; }
    public static ShortBuffer allocate(int n) { if (n < 0) throw new IllegalArgumentException(); return new ShortBuffer(new short[n], 0, n, n, 0); }
    public static ShortBuffer wrap(short[] a) { return new ShortBuffer(a, 0, a.length, a.length, 0); }
    public static ShortBuffer wrap(short[] a, int off, int len) { if (off < 0 || len < 0 || off + len > a.length) throw new IndexOutOfBoundsException(); return new ShortBuffer(a, 0, a.length, off + len, off); }
    public ShortBuffer slice() { ShortBuffer b = new ShortBuffer(hb, offset + position, remaining(), remaining(), 0); b.ro = ro; return b; }
    public ShortBuffer duplicate() { ShortBuffer b = new ShortBuffer(hb, offset, capacity, limit, position); b.mark = mark; b.ro = ro; return b; }
    public ShortBuffer asReadOnlyBuffer() { ShortBuffer b = duplicate(); b.ro = true; return b; }
    public boolean isReadOnly() { return ro; }
    public boolean hasArray() { return !ro; }
    public boolean isDirect() { return false; }
    public short[] array() { if (ro) throw new ReadOnlyBufferException(); return hb; }
    public int arrayOffset() { if (ro) throw new ReadOnlyBufferException(); return offset; }
    public short get() { return hb[offset + nextGet()]; }
    public short get(int i) { return hb[offset + check(i)]; }
    public ShortBuffer get(short[] d) { return get(d, 0, d.length); }
    public ShortBuffer get(short[] d, int off, int len) { if (off < 0 || len < 0 || off + len > d.length) throw new IndexOutOfBoundsException(); int p = nextGet(len); System.arraycopy(hb, offset + p, d, off, len); return this; }
    private void w() { if (ro) throw new ReadOnlyBufferException(); }
    public ShortBuffer put(short v) { w(); hb[offset + nextPut()] = v; return this; }
    public ShortBuffer put(int i, short v) { w(); hb[offset + check(i)] = v; return this; }
    public ShortBuffer put(short[] s) { return put(s, 0, s.length); }
    public ShortBuffer put(short[] s, int off, int len) { w(); if (off < 0 || len < 0 || off + len > s.length) throw new IndexOutOfBoundsException(); int p = nextPut(len); System.arraycopy(s, off, hb, offset + p, len); return this; }
    public ShortBuffer put(ShortBuffer src) { w(); if (src == this) throw new IllegalArgumentException(); int n = src.remaining(); int p = nextPut(n); int q = src.nextGet(n); System.arraycopy(src.hb, src.offset + q, hb, offset + p, n); return this; }
    public ShortBuffer compact() { w(); int n = remaining(); System.arraycopy(hb, offset + position, hb, offset, n); position = n; limit = capacity; mark = -1; return this; }
    public ShortBuffer clear() { super.clear(); return this; }
    public ShortBuffer flip() { super.flip(); return this; }
    public ShortBuffer rewind() { super.rewind(); return this; }
    public ShortBuffer mark() { super.mark(); return this; }
    public ShortBuffer reset() { super.reset(); return this; }
    public ShortBuffer position(int p) { super.position(p); return this; }
    public ShortBuffer limit(int l) { super.limit(l); return this; }
    public ByteOrder order() { return ByteOrder.nativeOrder(); }
    public int compareTo(ShortBuffer o) {
        int n = Math.min(remaining(), o.remaining());
        for (int i = 0; i < n; i++) { int c = Short.compare(get(position + i), o.get(o.position + i)); if (c != 0) return c; }
        return remaining() - o.remaining();
    }
    public boolean equals(Object o) {
        if (!(o instanceof ShortBuffer)) return false;
        ShortBuffer b = (ShortBuffer) o;
        if (remaining() != b.remaining()) return false;
        for (int i = 0; i < remaining(); i++) if (Short.compare(get(position + i), b.get(b.position + i)) != 0) return false;
        return true;
    }
    public int hashCode() { int h = 1; for (int i = limit - 1; i >= position; i--) h = 31 * h + (int) get(i); return h; }
    public String toString() { return "java.nio.ShortBuffer[pos=" + position + " lim=" + limit + " cap=" + capacity + "]"; }
}
