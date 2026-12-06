package java.math;

import java.util.Random;

/** Arbitrary-precision integers: sign + magnitude, little-endian 32-bit limbs (no leading zero limb). */
public class BigInteger extends Number implements Comparable<BigInteger> {
    final int signum;
    final int[] mag;

    public static final BigInteger ZERO = new BigInteger(0, new int[0]);
    public static final BigInteger ONE = valueOf(1);
    public static final BigInteger TWO = valueOf(2);
    public static final BigInteger TEN = valueOf(10);

    BigInteger(int signum, int[] mag) {
        int n = mag.length;
        while (n > 0 && mag[n - 1] == 0) n--;
        if (n != mag.length) { int[] m = new int[n]; System.arraycopy(mag, 0, m, 0, n); mag = m; }
        this.mag = mag;
        this.signum = n == 0 ? 0 : signum;
    }

    public BigInteger(String s) { this(s, 10); }

    public BigInteger(String s, int radix) {
        if (s == null) throw new NullPointerException();
        if (radix < 2 || radix > 36) throw new NumberFormatException("Radix out of range");
        int i = 0, n = s.length(), sg = 1;
        if (n == 0) throw new NumberFormatException("Zero length BigInteger");
        if (s.charAt(0) == '-') { sg = -1; i = 1; } else if (s.charAt(0) == '+') i = 1;
        if (i == n) throw new NumberFormatException("Zero length BigInteger");
        int[] m = new int[n / 4 + 2];
        int len = 0;
        for (; i < n; i++) {
            int d = Character.digit(s.charAt(i), radix);
            if (d < 0) throw new NumberFormatException("For input string: \"" + s + "\"");
            len = mulAddSmall(m, len, radix, d);
            if (len == m.length) { int[] b = new int[m.length * 2]; System.arraycopy(m, 0, b, 0, len); m = b; }
        }
        BigInteger r = new BigInteger(sg, trim(m, len));
        this.mag = r.mag; this.signum = r.signum;
    }

    public BigInteger(byte[] b) { this(fromBytes(b, 0, b.length)); }
    public BigInteger(int signum, byte[] b) {
        this(signum == 0 ? ZERO : new BigInteger(signum, magFromBytes(b)));
        if (signum < -1 || signum > 1) throw new NumberFormatException("Invalid signum value");
    }
    public BigInteger(int numBits, Random rnd) {
        this(1, randomMag(numBits, rnd));
    }
    private BigInteger(BigInteger o) { this.signum = o.signum; this.mag = o.mag; }

    private static int[] randomMag(int bits, Random rnd) {
        if (bits < 0) throw new IllegalArgumentException("numBits must be non-negative");
        int n = (bits + 31) >> 5;
        int[] m = new int[n];
        for (int i = 0; i < n; i++) m[i] = rnd.nextInt();
        if (n > 0 && (bits & 31) != 0) m[n - 1] &= (1 << (bits & 31)) - 1;
        return m;
    }
    private static int[] magFromBytes(byte[] b) {
        int[] m = new int[(b.length + 3) >> 2];
        for (int i = 0; i < b.length; i++) {
            int w = b.length - 1 - i;                      // byte i (big-endian) has weight 256^w
            m[w >> 2] |= (b[i] & 0xff) << ((w & 3) * 8);
        }
        return m;
    }
    private static BigInteger fromBytes(byte[] b, int off, int len) {
        if (len == 0) throw new NumberFormatException("Zero length BigInteger");
        boolean neg = b[off] < 0;
        int[] m = new int[(len + 3) >> 2];
        for (int i = 0; i < len; i++) {
            int w = len - 1 - i;
            int v = b[off + i] & 0xff;
            if (neg) v ^= 0xff;
            m[w >> 2] |= v << ((w & 3) * 8);
        }
        BigInteger r = new BigInteger(1, m);
        if (!neg) return r;
        return r.add(ONE).negate();
    }

    public static BigInteger valueOf(long v) {
        if (v == 0) return ZERO == null ? new BigInteger(0, new int[0]) : ZERO;
        int sg = 1;
        long a = v;
        if (v < 0) { sg = -1; a = -v; }
        int hi = (int) (a >>> 32), lo = (int) a;
        if (v == Long.MIN_VALUE) { hi = 0x80000000; lo = 0; }
        return new BigInteger(sg, hi != 0 ? new int[] { lo, hi } : new int[] { lo });
    }

    // ---------------------------------------------------------------- magnitude helpers
    private static int[] trim(int[] m, int n) {
        while (n > 0 && m[n - 1] == 0) n--;
        if (n == m.length) return m;
        int[] r = new int[n];
        System.arraycopy(m, 0, r, 0, n);
        return r;
    }
    /** m = m * f + add on the first len limbs; returns the new length */
    private static int mulAddSmall(int[] m, int len, int f, int add) {
        long carry = add & 0xffffffffL;
        long ff = f & 0xffffffffL;
        for (int i = 0; i < len; i++) {
            long p = (m[i] & 0xffffffffL) * ff + carry;
            m[i] = (int) p;
            carry = p >>> 32;
        }
        if (carry != 0) m[len++] = (int) carry;
        return len;
    }
    private static int cmpMag(int[] a, int[] b) {
        if (a.length != b.length) return a.length < b.length ? -1 : 1;
        for (int i = a.length - 1; i >= 0; i--) {
            if (a[i] != b[i]) return (a[i] & 0xffffffffL) < (b[i] & 0xffffffffL) ? -1 : 1;
        }
        return 0;
    }
    private static int[] addMag(int[] a, int[] b) {
        if (a.length < b.length) { int[] t = a; a = b; b = t; }
        int[] r = new int[a.length + 1];
        long c = 0;
        for (int i = 0; i < a.length; i++) {
            long s = (a[i] & 0xffffffffL) + (i < b.length ? (b[i] & 0xffffffffL) : 0) + c;
            r[i] = (int) s;
            c = s >>> 32;
        }
        r[a.length] = (int) c;
        return trim(r, r.length);
    }
    /** a - b, a >= b */
    private static int[] subMag(int[] a, int[] b) {
        int[] r = new int[a.length];
        long br = 0;
        for (int i = 0; i < a.length; i++) {
            long d = (a[i] & 0xffffffffL) - (i < b.length ? (b[i] & 0xffffffffL) : 0) - br;
            r[i] = (int) d;
            br = d < 0 ? 1 : 0;
        }
        return trim(r, r.length);
    }
    private static int[] mulMag(int[] a, int[] b) {
        if (a.length == 0 || b.length == 0) return new int[0];
        int[] r = new int[a.length + b.length];
        for (int i = 0; i < a.length; i++) {
            long c = 0, x = a[i] & 0xffffffffL;
            if (x == 0) continue;
            for (int j = 0; j < b.length; j++) {
                long p = x * (b[j] & 0xffffffffL) + (r[i + j] & 0xffffffffL) + c;
                r[i + j] = (int) p;
                c = p >>> 32;
            }
            r[i + b.length] = (int) c;
        }
        return trim(r, r.length);
    }
    /** divide in place by a small positive value; returns the remainder */
    private static int divSmall(int[] m, int len, int d) {
        long dd = d & 0xffffffffL, rem = 0;
        for (int i = len - 1; i >= 0; i--) {
            long cur = (rem << 32) | (m[i] & 0xffffffffL);
            long q = unsignedDiv(cur, dd);
            rem = cur - q * dd;
            m[i] = (int) q;
        }
        return (int) rem;
    }
    /** cur is an unsigned 64-bit value, d an unsigned 32-bit value (nonzero) */
    private static long unsignedDiv(long cur, long d) {
        if (cur >= 0) return cur / d;
        long q = ((cur >>> 1) / d) << 1;
        long r = cur - q * d;
        if (r >= d) q++;
        return q;
    }
    /** quotient and remainder of magnitudes (Knuth algorithm D) */
    private static int[][] divMag(int[] a, int[] b) {
        if (b.length == 0) throw new ArithmeticException("BigInteger divide by zero");
        if (cmpMag(a, b) < 0) return new int[][] { new int[0], a };
        if (b.length == 1) {
            int[] q = new int[a.length];
            System.arraycopy(a, 0, q, 0, a.length);
            int r = divSmall(q, q.length, b[0]);
            return new int[][] { trim(q, q.length), r == 0 ? new int[0] : new int[] { r } };
        }
        int s = Integer.numberOfLeadingZeros(b[b.length - 1]);
        int[] v = shlMag(b, s);
        int[] u0 = shlMag(a, s);
        int[] u = new int[a.length + 1];
        System.arraycopy(u0, 0, u, 0, u0.length);
        int n = v.length, m = a.length - n;
        int[] q = new int[m + 1];
        long vn1 = v[n - 1] & 0xffffffffL, vn2 = v[n - 2] & 0xffffffffL;
        for (int j = m; j >= 0; j--) {
            long num = ((u[j + n] & 0xffffffffL) << 32) | (u[j + n - 1] & 0xffffffffL);
            long qhat, rhat;
            if (num >= 0) { qhat = num / vn1; rhat = num - qhat * vn1; }
            else { qhat = unsignedDiv(num, vn1); rhat = num - qhat * vn1; }
            while (qhat > 0xffffffffL || (unsignedMul(qhat, vn2) ^ Long.MIN_VALUE) > (((rhat << 32) | (u[j + n - 2] & 0xffffffffL)) ^ Long.MIN_VALUE)) {
                qhat--; rhat += vn1;
                if (rhat > 0xffffffffL) break;
            }
            long borrow = 0, carry = 0;
            for (int i = 0; i < n; i++) {
                long p = qhat * (v[i] & 0xffffffffL) + carry;
                carry = p >>> 32;
                long t = (u[i + j] & 0xffffffffL) - (p & 0xffffffffL) - borrow;
                u[i + j] = (int) t;
                borrow = t < 0 ? 1 : 0;
            }
            long t = (u[j + n] & 0xffffffffL) - carry - borrow;
            u[j + n] = (int) t;
            if (t < 0) {                       // qhat was one too large: add v back
                qhat--;
                long c = 0;
                for (int i = 0; i < n; i++) {
                    long sum = (u[i + j] & 0xffffffffL) + (v[i] & 0xffffffffL) + c;
                    u[i + j] = (int) sum;
                    c = sum >>> 32;
                }
                u[j + n] += (int) c;
            }
            q[j] = (int) qhat;
        }
        int[] r = new int[n];
        System.arraycopy(u, 0, r, 0, n);
        return new int[][] { trim(q, q.length), shrMag(trim(r, r.length), s) };
    }
    private static long unsignedMul(long a, long b) { return a * b; }
    private static int[] shlMag(int[] a, int n) {
        if (a.length == 0) return a;
        int w = n >> 5, bits = n & 31;
        int[] r = new int[a.length + w + 1];
        for (int i = 0; i < a.length; i++) {
            r[i + w] |= a[i] << bits;
            if (bits != 0) r[i + w + 1] |= a[i] >>> (32 - bits);
        }
        return trim(r, r.length);
    }
    private static int[] shrMag(int[] a, int n) {
        int w = n >> 5, bits = n & 31;
        if (w >= a.length) return new int[0];
        int[] r = new int[a.length - w];
        for (int i = 0; i < r.length; i++) {
            r[i] = a[i + w] >>> bits;
            if (bits != 0 && i + w + 1 < a.length) r[i] |= a[i + w + 1] << (32 - bits);
        }
        return trim(r, r.length);
    }

    // ---------------------------------------------------------------- arithmetic
    public BigInteger add(BigInteger o) {
        if (o.signum == 0) return this;
        if (signum == 0) return o;
        if (signum == o.signum) return new BigInteger(signum, addMag(mag, o.mag));
        int c = cmpMag(mag, o.mag);
        if (c == 0) return ZERO;
        return c > 0 ? new BigInteger(signum, subMag(mag, o.mag)) : new BigInteger(o.signum, subMag(o.mag, mag));
    }
    public BigInteger subtract(BigInteger o) { return add(o.negate()); }
    public BigInteger multiply(BigInteger o) {
        if (signum == 0 || o.signum == 0) return ZERO;
        return new BigInteger(signum * o.signum, mulMag(mag, o.mag));
    }
    public BigInteger divide(BigInteger o) { return divideAndRemainder(o)[0]; }
    public BigInteger remainder(BigInteger o) { return divideAndRemainder(o)[1]; }
    public BigInteger[] divideAndRemainder(BigInteger o) {
        if (o.signum == 0) throw new ArithmeticException("BigInteger divide by zero");
        int[][] qr = divMag(mag, o.mag);
        return new BigInteger[] { new BigInteger(signum * o.signum, qr[0]), new BigInteger(signum, qr[1]) };
    }
    public BigInteger mod(BigInteger m) {
        if (m.signum <= 0) throw new ArithmeticException("BigInteger: modulus not positive");
        BigInteger r = remainder(m);
        return r.signum >= 0 ? r : r.add(m);
    }
    public BigInteger pow(int e) {
        if (e < 0) throw new ArithmeticException("Negative exponent");
        BigInteger r = ONE, b = this;
        while (e > 0) {
            if ((e & 1) != 0) r = r.multiply(b);
            e >>= 1;
            if (e > 0) b = b.multiply(b);
        }
        return r;
    }
    public BigInteger negate() { return signum == 0 ? this : new BigInteger(-signum, mag); }
    public BigInteger abs() { return signum >= 0 ? this : negate(); }
    public int signum() { return signum; }
    public BigInteger gcd(BigInteger o) {
        BigInteger a = abs(), b = o.abs();
        while (b.signum != 0) { BigInteger t = a.remainder(b); a = b; b = t; }
        return a;
    }
    public BigInteger modPow(BigInteger e, BigInteger m) {
        if (m.signum <= 0) throw new ArithmeticException("BigInteger: modulus not positive");
        if (e.signum < 0) return modInverse(m).modPow(e.negate(), m);
        BigInteger r = ONE.mod(m), b = mod(m);
        int bl = e.bitLength();
        for (int i = 0; i < bl; i++) {
            if (e.testBit(i)) r = r.multiply(b).mod(m);
            b = b.multiply(b).mod(m);
        }
        return r;
    }
    public BigInteger modInverse(BigInteger m) {
        if (m.signum <= 0) throw new ArithmeticException("BigInteger: modulus not positive");
        BigInteger a = mod(m), r0 = m, r1 = a, t0 = ZERO, t1 = ONE;
        while (r1.signum != 0) {
            BigInteger[] qr = r0.divideAndRemainder(r1);
            BigInteger t2 = t0.subtract(qr[0].multiply(t1));
            r0 = r1; r1 = qr[1]; t0 = t1; t1 = t2;
        }
        if (!r0.equals(ONE)) throw new ArithmeticException("BigInteger not invertible.");
        return t0.mod(m);
    }
    public BigInteger sqrt() {
        if (signum < 0) throw new ArithmeticException("Negative BigInteger");
        if (signum == 0) return this;
        BigInteger x = ONE.shiftLeft((bitLength() + 1) / 2);
        for (;;) {
            BigInteger y = x.add(divide(x)).shiftRight(1);
            if (y.compareTo(x) >= 0) return x;
            x = y;
        }
    }
    public BigInteger min(BigInteger o) { return compareTo(o) <= 0 ? this : o; }
    public BigInteger max(BigInteger o) { return compareTo(o) >= 0 ? this : o; }

    public boolean isProbablePrime(int certainty) {
        BigInteger n = abs();
        if (n.bitLength() <= 1) return false;
        if (n.compareTo(valueOf(4)) < 0) return true;
        if (!n.testBit(0)) return false;
        int[] small = { 3, 5, 7, 11, 13, 17, 19, 23, 29, 31, 37 };
        for (int i = 0; i < small.length; i++) {
            BigInteger p = valueOf(small[i]);
            if (n.equals(p)) return true;
            if (n.remainder(p).signum == 0) return false;
        }
        BigInteger nm1 = n.subtract(ONE);
        int s = nm1.getLowestSetBit();
        BigInteger d = nm1.shiftRight(s);
        int[] bases = { 2, 3, 5, 7, 11, 13, 17, 19, 23, 29, 31, 37 };
        for (int i = 0; i < bases.length; i++) {
            BigInteger x = valueOf(bases[i]).modPow(d, n);
            if (x.equals(ONE) || x.equals(nm1)) continue;
            boolean comp = true;
            for (int r = 1; r < s; r++) {
                x = x.multiply(x).mod(n);
                if (x.equals(nm1)) { comp = false; break; }
            }
            if (comp) return false;
        }
        return true;
    }
    public BigInteger nextProbablePrime() {
        if (signum < 0) throw new ArithmeticException("start < 0: " + this);
        BigInteger c = add(ONE);
        if (c.compareTo(TWO) <= 0) return TWO;
        if (!c.testBit(0)) c = c.add(ONE);
        while (!c.isProbablePrime(50)) c = c.add(TWO);
        return c;
    }
    public static BigInteger probablePrime(int bits, Random rnd) {
        if (bits < 2) throw new ArithmeticException("bitLength < 2");
        for (;;) {
            BigInteger c = new BigInteger(bits, rnd).setBit(bits - 1).setBit(0);
            if (c.isProbablePrime(50)) return c;
        }
    }

    // ---------------------------------------------------------------- bits
    public int bitLength() {
        if (mag.length == 0) return 0;
        int top = mag[mag.length - 1];
        int bl = (mag.length - 1) * 32 + 32 - Integer.numberOfLeadingZeros(top);
        if (signum < 0) {                       // exact powers of two have one bit less
            boolean pow2 = Integer.bitCount(top) == 1;
            for (int i = 0; i < mag.length - 1 && pow2; i++) if (mag[i] != 0) pow2 = false;
            if (pow2) bl--;
        }
        return bl;
    }
    public int bitCount() {
        int c = 0;
        if (signum >= 0) { for (int i = 0; i < mag.length; i++) c += Integer.bitCount(mag[i]); return c; }
        BigInteger t = negate().subtract(ONE);
        for (int i = 0; i < t.mag.length; i++) c += Integer.bitCount(t.mag[i]);
        return c;
    }
    public int getLowestSetBit() {
        if (signum == 0) return -1;
        int i = 0;
        while (mag[i] == 0) i++;
        return i * 32 + Integer.numberOfTrailingZeros(mag[i]);
    }
    /** limb i of the two's complement representation (sign-extended) */
    private int limb(int i) {
        if (i >= mag.length) return signum < 0 ? -1 : 0;
        if (signum >= 0) return mag[i];
        int j = 0;                             // two's complement: invert and add one
        while (j < mag.length && mag[j] == 0) j++;
        if (i < j) return 0;
        if (i == j) return -mag[i];
        return ~mag[i];
    }
    public boolean testBit(int n) {
        if (n < 0) throw new ArithmeticException("Negative bit address");
        return (limb(n >> 5) & (1 << (n & 31))) != 0;
    }
    private static BigInteger fromLimbs(int[] l) {          // two's complement limbs -> value
        if (l.length == 0) return ZERO;
        if (l[l.length - 1] >= 0) return new BigInteger(1, l);
        int[] m = new int[l.length];
        boolean carry = true;
        for (int i = 0; i < l.length; i++) {
            int v = ~l[i];
            if (carry) { v++; carry = v == 0; }
            m[i] = v;
        }
        return new BigInteger(-1, m);
    }
    private BigInteger bitop(BigInteger o, int kind) {
        int n = Math.max(mag.length, o.mag.length) + 1;
        int[] r = new int[n];
        for (int i = 0; i < n; i++) {
            int a = limb(i), b = o.limb(i);
            r[i] = kind == 0 ? (a & b) : kind == 1 ? (a | b) : kind == 2 ? (a ^ b) : (a & ~b);
        }
        return fromLimbs(r);
    }
    public BigInteger and(BigInteger o) { return bitop(o, 0); }
    public BigInteger or(BigInteger o) { return bitop(o, 1); }
    public BigInteger xor(BigInteger o) { return bitop(o, 2); }
    public BigInteger andNot(BigInteger o) { return bitop(o, 3); }
    public BigInteger not() { return negate().subtract(ONE); }
    public BigInteger setBit(int n) { return or(ONE.shiftLeft(n)); }
    public BigInteger clearBit(int n) { return andNot(ONE.shiftLeft(n)); }
    public BigInteger flipBit(int n) { return xor(ONE.shiftLeft(n)); }
    public BigInteger shiftLeft(int n) {
        if (n < 0) return shiftRight(-n);
        if (signum == 0 || n == 0) return this;
        return new BigInteger(signum, shlMag(mag, n));
    }
    public BigInteger shiftRight(int n) {
        if (n < 0) return shiftLeft(-n);
        if (signum == 0 || n == 0) return this;
        if (signum > 0) return new BigInteger(1, shrMag(mag, n));
        BigInteger q = new BigInteger(1, shrMag(mag, n));        // floor for negatives
        boolean lost = false;
        int w = n >> 5;
        for (int i = 0; i < w && i < mag.length && !lost; i++) if (mag[i] != 0) lost = true;
        if (!lost && w < mag.length && (n & 31) != 0 && (mag[w] & ((1 << (n & 31)) - 1)) != 0) lost = true;
        q = lost ? q.add(ONE) : q;
        return q.negate();
    }

    // ---------------------------------------------------------------- comparison and conversion
    public int compareTo(BigInteger o) {
        if (signum != o.signum) return signum < o.signum ? -1 : 1;
        int c = cmpMag(mag, o.mag);
        return signum >= 0 ? c : -c;
    }
    public boolean equals(Object x) {
        if (x == this) return true;
        if (!(x instanceof BigInteger)) return false;
        BigInteger o = (BigInteger) x;
        return signum == o.signum && cmpMag(mag, o.mag) == 0;
    }
    public int hashCode() {
        int h = 0;
        for (int i = mag.length - 1; i >= 0; i--) h = 31 * h + mag[i];
        return h * signum;
    }
    public String toString() { return toString(10); }
    public String toString(int radix) {
        if (radix < 2 || radix > 36) radix = 10;
        if (signum == 0) return "0";
        int chunk = 1, base = radix;
        while ((long) base * radix <= 0x7fffffffL) { base *= radix; chunk++; }
        int[] t = new int[mag.length];
        System.arraycopy(mag, 0, t, 0, mag.length);
        int len = t.length;
        StringBuffer sb = new StringBuffer();
        while (len > 0) {
            int r = divSmall(t, len, base);
            while (len > 0 && t[len - 1] == 0) len--;
            for (int i = 0; i < chunk; i++) {
                if (len == 0 && r == 0) break;
                sb.append(Character.forDigit(r % radix, radix));
                r /= radix;
            }
        }
        if (signum < 0) sb.append('-');
        return sb.reverse().toString();
    }
    public int intValue() { return signum == 0 ? 0 : limb(0); }
    public long longValue() {
        if (signum == 0) return 0;
        return ((long) limb(1) << 32) | (limb(0) & 0xffffffffL);
    }
    public int intValueExact() { if (bitLength() > 31) throw new ArithmeticException("BigInteger out of int range"); return intValue(); }
    public long longValueExact() { if (bitLength() > 63) throw new ArithmeticException("BigInteger out of long range"); return longValue(); }
    public double doubleValue() {
        if (signum == 0) return 0.0;
        int bl = mag.length * 32 - Integer.numberOfLeadingZeros(mag[mag.length - 1]);
        double r;
        if (bl <= 63) r = (double) abs().longValue();
        else {
            int shift = bl - 55;
            BigInteger top = abs().shiftRight(shift);
            long t = top.longValue();
            boolean sticky = false;
            for (int i = 0; i < (shift >> 5) && !sticky; i++) if (mag[i] != 0) sticky = true;
            if (!sticky && (shift & 31) != 0 && (mag[shift >> 5] & ((1 << (shift & 31)) - 1)) != 0) sticky = true;
            if (sticky) t |= 1;
            r = (double) t;
            for (int i = 0; i < shift && r != Double.POSITIVE_INFINITY; i++) r *= 2.0;
        }
        return signum < 0 ? -r : r;
    }
    public float floatValue() { return (float) doubleValue(); }
    public byte[] toByteArray() {
        int bl = bitLength() / 8 + 1;
        byte[] b = new byte[bl];
        for (int i = 0; i < bl; i++) b[bl - 1 - i] = (byte) (limb(i >> 2) >>> ((i & 3) * 8));
        return b;
    }
}
