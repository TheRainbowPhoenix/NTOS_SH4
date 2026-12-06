package java.nio;
public class LongBuffer extends Buffer implements Comparable<LongBuffer> {
    final long[] hb; final int offset; boolean ro;
    LongBuffer(long[] a, int off, int cap, int lim, int pos) { super(cap); hb = a; offset = off; limit = lim; position = pos; }
    public static LongBuffer allocate(int n) { if (n < 0) throw new IllegalArgumentException(); return new LongBuffer(new long[n], 0, n, n, 0); }
    public static LongBuffer wrap(long[] a) { return new LongBuffer(a, 0, a.length, a.length, 0); }
    public static LongBuffer wrap(long[] a, int off, int len) { if (off < 0 || len < 0 || off + len > a.length) throw new IndexOutOfBoundsException(); return new LongBuffer(a, 0, a.length, off + len, off); }
    public LongBuffer slice() { LongBuffer b = new LongBuffer(hb, offset + position, remaining(), remaining(), 0); b.ro = ro; return b; }
    public LongBuffer duplicate() { LongBuffer b = new LongBuffer(hb, offset, capacity, limit, position); b.mark = mark; b.ro = ro; return b; }
    public LongBuffer asReadOnlyBuffer() { LongBuffer b = duplicate(); b.ro = true; return b; }
    public boolean isReadOnly() { return ro; }
    public boolean hasArray() { return !ro; }
    public boolean isDirect() { return false; }
    public long[] array() { if (ro) throw new ReadOnlyBufferException(); return hb; }
    public int arrayOffset() { if (ro) throw new ReadOnlyBufferException(); return offset; }
    public long get() { return hb[offset + nextGet()]; }
    public long get(int i) { return hb[offset + check(i)]; }
    public LongBuffer get(long[] d) { return get(d, 0, d.length); }
    public LongBuffer get(long[] d, int off, int len) { if (off < 0 || len < 0 || off + len > d.length) throw new IndexOutOfBoundsException(); int p = nextGet(len); System.arraycopy(hb, offset + p, d, off, len); return this; }
    private void w() { if (ro) throw new ReadOnlyBufferException(); }
    public LongBuffer put(long v) { w(); hb[offset + nextPut()] = v; return this; }
    public LongBuffer put(int i, long v) { w(); hb[offset + check(i)] = v; return this; }
    public LongBuffer put(long[] s) { return put(s, 0, s.length); }
    public LongBuffer put(long[] s, int off, int len) { w(); if (off < 0 || len < 0 || off + len > s.length) throw new IndexOutOfBoundsException(); int p = nextPut(len); System.arraycopy(s, off, hb, offset + p, len); return this; }
    public LongBuffer put(LongBuffer src) { w(); if (src == this) throw new IllegalArgumentException(); int n = src.remaining(); int p = nextPut(n); int q = src.nextGet(n); System.arraycopy(src.hb, src.offset + q, hb, offset + p, n); return this; }
    public LongBuffer compact() { w(); int n = remaining(); System.arraycopy(hb, offset + position, hb, offset, n); position = n; limit = capacity; mark = -1; return this; }
    public LongBuffer clear() { super.clear(); return this; }
    public LongBuffer flip() { super.flip(); return this; }
    public LongBuffer rewind() { super.rewind(); return this; }
    public LongBuffer mark() { super.mark(); return this; }
    public LongBuffer reset() { super.reset(); return this; }
    public LongBuffer position(int p) { super.position(p); return this; }
    public LongBuffer limit(int l) { super.limit(l); return this; }
    public ByteOrder order() { return ByteOrder.nativeOrder(); }
    public int compareTo(LongBuffer o) {
        int n = Math.min(remaining(), o.remaining());
        for (int i = 0; i < n; i++) { int c = Long.compare(get(position + i), o.get(o.position + i)); if (c != 0) return c; }
        return remaining() - o.remaining();
    }
    public boolean equals(Object o) {
        if (!(o instanceof LongBuffer)) return false;
        LongBuffer b = (LongBuffer) o;
        if (remaining() != b.remaining()) return false;
        for (int i = 0; i < remaining(); i++) if (Long.compare(get(position + i), b.get(b.position + i)) != 0) return false;
        return true;
    }
    public int hashCode() { int h = 1; for (int i = limit - 1; i >= position; i--) h = 31 * h + (int) get(i); return h; }
    public String toString() { return "java.nio.LongBuffer[pos=" + position + " lim=" + limit + " cap=" + capacity + "]"; }
}
