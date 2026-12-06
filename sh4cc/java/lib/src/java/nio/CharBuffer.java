package java.nio;
public class CharBuffer extends Buffer implements Comparable<CharBuffer>, CharSequence {
    final char[] hb; final int offset; boolean ro;
    CharBuffer(char[] a, int off, int cap, int lim, int pos) { super(cap); hb = a; offset = off; limit = lim; position = pos; }
    public static CharBuffer allocate(int n) { if (n < 0) throw new IllegalArgumentException(); return new CharBuffer(new char[n], 0, n, n, 0); }
    public static CharBuffer wrap(char[] a) { return new CharBuffer(a, 0, a.length, a.length, 0); }
    public static CharBuffer wrap(char[] a, int off, int len) { if (off < 0 || len < 0 || off + len > a.length) throw new IndexOutOfBoundsException(); return new CharBuffer(a, 0, a.length, off + len, off); }
    public CharBuffer slice() { CharBuffer b = new CharBuffer(hb, offset + position, remaining(), remaining(), 0); b.ro = ro; return b; }
    public CharBuffer duplicate() { CharBuffer b = new CharBuffer(hb, offset, capacity, limit, position); b.mark = mark; b.ro = ro; return b; }
    public CharBuffer asReadOnlyBuffer() { CharBuffer b = duplicate(); b.ro = true; return b; }
    public boolean isReadOnly() { return ro; }
    public boolean hasArray() { return !ro; }
    public boolean isDirect() { return false; }
    public char[] array() { if (ro) throw new ReadOnlyBufferException(); return hb; }
    public int arrayOffset() { if (ro) throw new ReadOnlyBufferException(); return offset; }
    public char get() { return hb[offset + nextGet()]; }
    public char get(int i) { return hb[offset + check(i)]; }
    public CharBuffer get(char[] d) { return get(d, 0, d.length); }
    public CharBuffer get(char[] d, int off, int len) { if (off < 0 || len < 0 || off + len > d.length) throw new IndexOutOfBoundsException(); int p = nextGet(len); System.arraycopy(hb, offset + p, d, off, len); return this; }
    private void w() { if (ro) throw new ReadOnlyBufferException(); }
    public CharBuffer put(char v) { w(); hb[offset + nextPut()] = v; return this; }
    public CharBuffer put(int i, char v) { w(); hb[offset + check(i)] = v; return this; }
    public CharBuffer put(char[] s) { return put(s, 0, s.length); }
    public CharBuffer put(char[] s, int off, int len) { w(); if (off < 0 || len < 0 || off + len > s.length) throw new IndexOutOfBoundsException(); int p = nextPut(len); System.arraycopy(s, off, hb, offset + p, len); return this; }
    public CharBuffer put(CharBuffer src) { w(); if (src == this) throw new IllegalArgumentException(); int n = src.remaining(); int p = nextPut(n); int q = src.nextGet(n); System.arraycopy(src.hb, src.offset + q, hb, offset + p, n); return this; }
    public CharBuffer compact() { w(); int n = remaining(); System.arraycopy(hb, offset + position, hb, offset, n); position = n; limit = capacity; mark = -1; return this; }
    public CharBuffer clear() { super.clear(); return this; }
    public CharBuffer flip() { super.flip(); return this; }
    public CharBuffer rewind() { super.rewind(); return this; }
    public CharBuffer mark() { super.mark(); return this; }
    public CharBuffer reset() { super.reset(); return this; }
    public CharBuffer position(int p) { super.position(p); return this; }
    public CharBuffer limit(int l) { super.limit(l); return this; }
    public ByteOrder order() { return ByteOrder.nativeOrder(); }
    public int compareTo(CharBuffer o) {
        int n = Math.min(remaining(), o.remaining());
        for (int i = 0; i < n; i++) { int c = Character.compare(get(position + i), o.get(o.position + i)); if (c != 0) return c; }
        return remaining() - o.remaining();
    }
    public boolean equals(Object o) {
        if (!(o instanceof CharBuffer)) return false;
        CharBuffer b = (CharBuffer) o;
        if (remaining() != b.remaining()) return false;
        for (int i = 0; i < remaining(); i++) if (Character.compare(get(position + i), b.get(b.position + i)) != 0) return false;
        return true;
    }
    public int hashCode() { int h = 1; for (int i = limit - 1; i >= position; i--) h = 31 * h + (int) get(i); return h; }
    public char charAt(int i) { return get(position + i); }
    public int length() { return remaining(); }
    public CharSequence subSequence(int s, int e) { CharBuffer b = duplicate(); b.position(position + s); b.limit(position + e); return b; }
    public String toString() { return new String(hb, offset + position, remaining()); }
    public static CharBuffer wrap(CharSequence cs) { return wrap(cs.toString().toCharArray()); }
    public CharBuffer put(String s) { return put(s.toCharArray()); }
}
