package java.util;
public class BitSet implements Cloneable, java.io.Serializable {
    private int[] w;
    public BitSet() { w = new int[2]; }
    public BitSet(int nbits) { if (nbits < 0) throw new NegativeArraySizeException("nbits < 0: " + nbits); w = new int[(nbits + 31) >> 5 > 0 ? (nbits + 31) >> 5 : 1]; }
    private void ensure(int i) { if (i >= w.length) { int[] b = new int[Math.max(w.length * 2, i + 1)]; System.arraycopy(w, 0, b, 0, w.length); w = b; } }
    public void set(int i) { if (i < 0) throw new IndexOutOfBoundsException("bitIndex < 0: " + i); ensure(i >> 5); w[i >> 5] |= 1 << (i & 31); }
    public void set(int i, boolean v) { if (v) set(i); else clear(i); }
    public void set(int f, int t) { for (int i = f; i < t; i++) set(i); }
    public void clear(int i) { if (i < 0) throw new IndexOutOfBoundsException("bitIndex < 0: " + i); if ((i >> 5) < w.length) w[i >> 5] &= ~(1 << (i & 31)); }
    public void clear() { for (int i = 0; i < w.length; i++) w[i] = 0; }
    public void flip(int i) { if (get(i)) clear(i); else set(i); }
    public boolean get(int i) { if (i < 0) throw new IndexOutOfBoundsException("bitIndex < 0: " + i); return (i >> 5) < w.length && (w[i >> 5] & (1 << (i & 31))) != 0; }
    public int cardinality() { int c = 0; for (int i = 0; i < w.length; i++) c += Integer.bitCount(w[i]); return c; }
    public int length() { for (int i = w.length - 1; i >= 0; i--) if (w[i] != 0) return i * 32 + 32 - nlz(w[i]); return 0; }
    private static int nlz(int x) { int n = 0; while (n < 32 && (x & (0x80000000 >>> n)) == 0) n++; return n; }
    public int size() { return w.length * 32; }
    public boolean isEmpty() { for (int i = 0; i < w.length; i++) if (w[i] != 0) return false; return true; }
    public int nextSetBit(int f) { for (int i = f; i < w.length * 32; i++) if (get(i)) return i; return -1; }
    public int nextClearBit(int f) { int i = f; while (get(i)) i++; return i; }
    public void and(BitSet o) { for (int i = 0; i < w.length; i++) w[i] &= i < o.w.length ? o.w[i] : 0; }
    public void or(BitSet o) { ensure(o.w.length - 1); for (int i = 0; i < o.w.length; i++) w[i] |= o.w[i]; }
    public void xor(BitSet o) { ensure(o.w.length - 1); for (int i = 0; i < o.w.length; i++) w[i] ^= o.w[i]; }
    public void andNot(BitSet o) { for (int i = 0; i < w.length && i < o.w.length; i++) w[i] &= ~o.w[i]; }
    public boolean intersects(BitSet o) { for (int i = 0; i < w.length && i < o.w.length; i++) if ((w[i] & o.w[i]) != 0) return true; return false; }
    public boolean equals(Object o) { if (!(o instanceof BitSet)) return false; BitSet b = (BitSet) o; int n = Math.max(w.length, b.w.length); for (int i = 0; i < n; i++) if ((i < w.length ? w[i] : 0) != (i < b.w.length ? b.w[i] : 0)) return false; return true; }
    public int hashCode() { long h = 1234; for (int i = w.length; --i >= 0; ) { long x = (i & 1) == 0 ? 0 : 0; } int hh = 1234; for (int i = 0; i < w.length; i++) hh ^= w[i] * (i + 1); return hh; }
    public Object clone() { BitSet b = new BitSet(w.length * 32); System.arraycopy(w, 0, b.w, 0, w.length); return b; }
    public String toString() { StringBuffer sb = new StringBuffer("{"); boolean first = true; for (int i = 0; i < w.length * 32; i++) if (get(i)) { if (!first) sb.append(", "); sb.append(i); first = false; } return sb.append('}').toString(); }
}
