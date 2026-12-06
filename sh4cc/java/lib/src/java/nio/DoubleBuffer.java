package java.nio;
public class DoubleBuffer extends Buffer implements Comparable<DoubleBuffer> {
    final double[] hb; final int offset; boolean ro;
    DoubleBuffer(double[] a, int off, int cap, int lim, int pos) { super(cap); hb = a; offset = off; limit = lim; position = pos; }
    public static DoubleBuffer allocate(int n) { if (n < 0) throw new IllegalArgumentException(); return new DoubleBuffer(new double[n], 0, n, n, 0); }
    public static DoubleBuffer wrap(double[] a) { return new DoubleBuffer(a, 0, a.length, a.length, 0); }
    public static DoubleBuffer wrap(double[] a, int off, int len) { if (off < 0 || len < 0 || off + len > a.length) throw new IndexOutOfBoundsException(); return new DoubleBuffer(a, 0, a.length, off + len, off); }
    public DoubleBuffer slice() { DoubleBuffer b = new DoubleBuffer(hb, offset + position, remaining(), remaining(), 0); b.ro = ro; return b; }
    public DoubleBuffer duplicate() { DoubleBuffer b = new DoubleBuffer(hb, offset, capacity, limit, position); b.mark = mark; b.ro = ro; return b; }
    public DoubleBuffer asReadOnlyBuffer() { DoubleBuffer b = duplicate(); b.ro = true; return b; }
    public boolean isReadOnly() { return ro; }
    public boolean hasArray() { return !ro; }
    public boolean isDirect() { return false; }
    public double[] array() { if (ro) throw new ReadOnlyBufferException(); return hb; }
    public int arrayOffset() { if (ro) throw new ReadOnlyBufferException(); return offset; }
    public double get() { return hb[offset + nextGet()]; }
    public double get(int i) { return hb[offset + check(i)]; }
    public DoubleBuffer get(double[] d) { return get(d, 0, d.length); }
    public DoubleBuffer get(double[] d, int off, int len) { if (off < 0 || len < 0 || off + len > d.length) throw new IndexOutOfBoundsException(); int p = nextGet(len); System.arraycopy(hb, offset + p, d, off, len); return this; }
    private void w() { if (ro) throw new ReadOnlyBufferException(); }
    public DoubleBuffer put(double v) { w(); hb[offset + nextPut()] = v; return this; }
    public DoubleBuffer put(int i, double v) { w(); hb[offset + check(i)] = v; return this; }
    public DoubleBuffer put(double[] s) { return put(s, 0, s.length); }
    public DoubleBuffer put(double[] s, int off, int len) { w(); if (off < 0 || len < 0 || off + len > s.length) throw new IndexOutOfBoundsException(); int p = nextPut(len); System.arraycopy(s, off, hb, offset + p, len); return this; }
    public DoubleBuffer put(DoubleBuffer src) { w(); if (src == this) throw new IllegalArgumentException(); int n = src.remaining(); int p = nextPut(n); int q = src.nextGet(n); System.arraycopy(src.hb, src.offset + q, hb, offset + p, n); return this; }
    public DoubleBuffer compact() { w(); int n = remaining(); System.arraycopy(hb, offset + position, hb, offset, n); position = n; limit = capacity; mark = -1; return this; }
    public DoubleBuffer clear() { super.clear(); return this; }
    public DoubleBuffer flip() { super.flip(); return this; }
    public DoubleBuffer rewind() { super.rewind(); return this; }
    public DoubleBuffer mark() { super.mark(); return this; }
    public DoubleBuffer reset() { super.reset(); return this; }
    public DoubleBuffer position(int p) { super.position(p); return this; }
    public DoubleBuffer limit(int l) { super.limit(l); return this; }
    public ByteOrder order() { return ByteOrder.nativeOrder(); }
    public int compareTo(DoubleBuffer o) {
        int n = Math.min(remaining(), o.remaining());
        for (int i = 0; i < n; i++) { int c = Double.compare(get(position + i), o.get(o.position + i)); if (c != 0) return c; }
        return remaining() - o.remaining();
    }
    public boolean equals(Object o) {
        if (!(o instanceof DoubleBuffer)) return false;
        DoubleBuffer b = (DoubleBuffer) o;
        if (remaining() != b.remaining()) return false;
        for (int i = 0; i < remaining(); i++) if (Double.compare(get(position + i), b.get(b.position + i)) != 0) return false;
        return true;
    }
    public int hashCode() { int h = 1; for (int i = limit - 1; i >= position; i--) h = 31 * h + (int) get(i); return h; }
    public String toString() { return "java.nio.DoubleBuffer[pos=" + position + " lim=" + limit + " cap=" + capacity + "]"; }
}
