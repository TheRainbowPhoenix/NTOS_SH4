package java.nio;
public class FloatBuffer extends Buffer implements Comparable<FloatBuffer> {
    final float[] hb; final int offset; boolean ro;
    FloatBuffer(float[] a, int off, int cap, int lim, int pos) { super(cap); hb = a; offset = off; limit = lim; position = pos; }
    public static FloatBuffer allocate(int n) { if (n < 0) throw new IllegalArgumentException(); return new FloatBuffer(new float[n], 0, n, n, 0); }
    public static FloatBuffer wrap(float[] a) { return new FloatBuffer(a, 0, a.length, a.length, 0); }
    public static FloatBuffer wrap(float[] a, int off, int len) { if (off < 0 || len < 0 || off + len > a.length) throw new IndexOutOfBoundsException(); return new FloatBuffer(a, 0, a.length, off + len, off); }
    public FloatBuffer slice() { FloatBuffer b = new FloatBuffer(hb, offset + position, remaining(), remaining(), 0); b.ro = ro; return b; }
    public FloatBuffer duplicate() { FloatBuffer b = new FloatBuffer(hb, offset, capacity, limit, position); b.mark = mark; b.ro = ro; return b; }
    public FloatBuffer asReadOnlyBuffer() { FloatBuffer b = duplicate(); b.ro = true; return b; }
    public boolean isReadOnly() { return ro; }
    public boolean hasArray() { return !ro; }
    public boolean isDirect() { return false; }
    public float[] array() { if (ro) throw new ReadOnlyBufferException(); return hb; }
    public int arrayOffset() { if (ro) throw new ReadOnlyBufferException(); return offset; }
    public float get() { return hb[offset + nextGet()]; }
    public float get(int i) { return hb[offset + check(i)]; }
    public FloatBuffer get(float[] d) { return get(d, 0, d.length); }
    public FloatBuffer get(float[] d, int off, int len) { if (off < 0 || len < 0 || off + len > d.length) throw new IndexOutOfBoundsException(); int p = nextGet(len); System.arraycopy(hb, offset + p, d, off, len); return this; }
    private void w() { if (ro) throw new ReadOnlyBufferException(); }
    public FloatBuffer put(float v) { w(); hb[offset + nextPut()] = v; return this; }
    public FloatBuffer put(int i, float v) { w(); hb[offset + check(i)] = v; return this; }
    public FloatBuffer put(float[] s) { return put(s, 0, s.length); }
    public FloatBuffer put(float[] s, int off, int len) { w(); if (off < 0 || len < 0 || off + len > s.length) throw new IndexOutOfBoundsException(); int p = nextPut(len); System.arraycopy(s, off, hb, offset + p, len); return this; }
    public FloatBuffer put(FloatBuffer src) { w(); if (src == this) throw new IllegalArgumentException(); int n = src.remaining(); int p = nextPut(n); int q = src.nextGet(n); System.arraycopy(src.hb, src.offset + q, hb, offset + p, n); return this; }
    public FloatBuffer compact() { w(); int n = remaining(); System.arraycopy(hb, offset + position, hb, offset, n); position = n; limit = capacity; mark = -1; return this; }
    public FloatBuffer clear() { super.clear(); return this; }
    public FloatBuffer flip() { super.flip(); return this; }
    public FloatBuffer rewind() { super.rewind(); return this; }
    public FloatBuffer mark() { super.mark(); return this; }
    public FloatBuffer reset() { super.reset(); return this; }
    public FloatBuffer position(int p) { super.position(p); return this; }
    public FloatBuffer limit(int l) { super.limit(l); return this; }
    public ByteOrder order() { return ByteOrder.nativeOrder(); }
    public int compareTo(FloatBuffer o) {
        int n = Math.min(remaining(), o.remaining());
        for (int i = 0; i < n; i++) { int c = Float.compare(get(position + i), o.get(o.position + i)); if (c != 0) return c; }
        return remaining() - o.remaining();
    }
    public boolean equals(Object o) {
        if (!(o instanceof FloatBuffer)) return false;
        FloatBuffer b = (FloatBuffer) o;
        if (remaining() != b.remaining()) return false;
        for (int i = 0; i < remaining(); i++) if (Float.compare(get(position + i), b.get(b.position + i)) != 0) return false;
        return true;
    }
    public int hashCode() { int h = 1; for (int i = limit - 1; i >= position; i--) h = 31 * h + (int) get(i); return h; }
    public String toString() { return "java.nio.FloatBuffer[pos=" + position + " lim=" + limit + " cap=" + capacity + "]"; }
}
