package java.nio;
public class IntBuffer extends Buffer implements Comparable<IntBuffer> {
    final int[] hb; final int offset; boolean ro;
    IntBuffer(int[] a, int off, int cap, int lim, int pos) { super(cap); hb = a; offset = off; limit = lim; position = pos; }
    public static IntBuffer allocate(int n) { if (n < 0) throw new IllegalArgumentException(); return new IntBuffer(new int[n], 0, n, n, 0); }
    public static IntBuffer wrap(int[] a) { return new IntBuffer(a, 0, a.length, a.length, 0); }
    public static IntBuffer wrap(int[] a, int off, int len) { if (off < 0 || len < 0 || off + len > a.length) throw new IndexOutOfBoundsException(); return new IntBuffer(a, 0, a.length, off + len, off); }
    public IntBuffer slice() { IntBuffer b = new IntBuffer(hb, offset + position, remaining(), remaining(), 0); b.ro = ro; return b; }
    public IntBuffer duplicate() { IntBuffer b = new IntBuffer(hb, offset, capacity, limit, position); b.mark = mark; b.ro = ro; return b; }
    public IntBuffer asReadOnlyBuffer() { IntBuffer b = duplicate(); b.ro = true; return b; }
    public boolean isReadOnly() { return ro; }
    public boolean hasArray() { return !ro; }
    public boolean isDirect() { return false; }
    public int[] array() { if (ro) throw new ReadOnlyBufferException(); return hb; }
    public int arrayOffset() { if (ro) throw new ReadOnlyBufferException(); return offset; }
    public int get() { return hb[offset + nextGet()]; }
    public int get(int i) { return hb[offset + check(i)]; }
    public IntBuffer get(int[] d) { return get(d, 0, d.length); }
    public IntBuffer get(int[] d, int off, int len) { if (off < 0 || len < 0 || off + len > d.length) throw new IndexOutOfBoundsException(); int p = nextGet(len); System.arraycopy(hb, offset + p, d, off, len); return this; }
    private void w() { if (ro) throw new ReadOnlyBufferException(); }
    public IntBuffer put(int v) { w(); hb[offset + nextPut()] = v; return this; }
    public IntBuffer put(int i, int v) { w(); hb[offset + check(i)] = v; return this; }
    public IntBuffer put(int[] s) { return put(s, 0, s.length); }
    public IntBuffer put(int[] s, int off, int len) { w(); if (off < 0 || len < 0 || off + len > s.length) throw new IndexOutOfBoundsException(); int p = nextPut(len); System.arraycopy(s, off, hb, offset + p, len); return this; }
    public IntBuffer put(IntBuffer src) { w(); if (src == this) throw new IllegalArgumentException(); int n = src.remaining(); int p = nextPut(n); int q = src.nextGet(n); System.arraycopy(src.hb, src.offset + q, hb, offset + p, n); return this; }
    public IntBuffer compact() { w(); int n = remaining(); System.arraycopy(hb, offset + position, hb, offset, n); position = n; limit = capacity; mark = -1; return this; }
    public IntBuffer clear() { super.clear(); return this; }
    public IntBuffer flip() { super.flip(); return this; }
    public IntBuffer rewind() { super.rewind(); return this; }
    public IntBuffer mark() { super.mark(); return this; }
    public IntBuffer reset() { super.reset(); return this; }
    public IntBuffer position(int p) { super.position(p); return this; }
    public IntBuffer limit(int l) { super.limit(l); return this; }
    public ByteOrder order() { return ByteOrder.nativeOrder(); }
    public int compareTo(IntBuffer o) {
        int n = Math.min(remaining(), o.remaining());
        for (int i = 0; i < n; i++) { int c = Integer.compare(get(position + i), o.get(o.position + i)); if (c != 0) return c; }
        return remaining() - o.remaining();
    }
    public boolean equals(Object o) {
        if (!(o instanceof IntBuffer)) return false;
        IntBuffer b = (IntBuffer) o;
        if (remaining() != b.remaining()) return false;
        for (int i = 0; i < remaining(); i++) if (Integer.compare(get(position + i), b.get(b.position + i)) != 0) return false;
        return true;
    }
    public int hashCode() { int h = 1; for (int i = limit - 1; i >= position; i--) h = 31 * h + (int) get(i); return h; }
    public String toString() { return "java.nio.IntBuffer[pos=" + position + " lim=" + limit + " cap=" + capacity + "]"; }
}
