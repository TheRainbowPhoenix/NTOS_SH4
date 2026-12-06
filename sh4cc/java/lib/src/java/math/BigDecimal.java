package java.math;

/** Arbitrary-precision signed decimal: unscaled BigInteger * 10^-scale. */
public class BigDecimal extends Number implements Comparable<BigDecimal> {
    private final BigInteger intVal;
    private final int scale;

    public static final BigDecimal ZERO = new BigDecimal(BigInteger.ZERO, 0);
    public static final BigDecimal ONE = new BigDecimal(BigInteger.ONE, 0);
    public static final BigDecimal TEN = new BigDecimal(BigInteger.TEN, 0);
    public static final int ROUND_UP = 0, ROUND_DOWN = 1, ROUND_CEILING = 2, ROUND_FLOOR = 3, ROUND_HALF_UP = 4,
        ROUND_HALF_DOWN = 5, ROUND_HALF_EVEN = 6, ROUND_UNNECESSARY = 7;

    public BigDecimal(BigInteger v, int scale) { this.intVal = v; this.scale = scale; }
    public BigDecimal(BigInteger v) { this(v, 0); }
    public BigDecimal(int v) { this(BigInteger.valueOf(v), 0); }
    public BigDecimal(long v) { this(BigInteger.valueOf(v), 0); }
    public BigDecimal(String s) {
        int n = s.length();
        if (n == 0) throw new NumberFormatException("Index 0 out of bounds for length 0");
        int i = 0, exp = 0;
        boolean neg = false;
        if (s.charAt(0) == '-') { neg = true; i++; } else if (s.charAt(0) == '+') i++;
        StringBuffer digits = new StringBuffer();
        int sc = 0;
        boolean dot = false, any = false;
        for (; i < n; i++) {
            char c = s.charAt(i);
            if (c >= '0' && c <= '9') { digits.append(c); any = true; if (dot) sc++; }
            else if (c == '.' && !dot) dot = true;
            else if ((c == 'e' || c == 'E') && any) {
                String e = s.substring(i + 1);
                if (e.length() > 0 && e.charAt(0) == '+') e = e.substring(1);
                try { exp = Integer.parseInt(e); } catch (NumberFormatException x) { throw new NumberFormatException("Character array contains an invalid exponent."); }
                break;
            } else throw new NumberFormatException("Character " + c + " is neither a decimal digit number, decimal point, nor \"e\" notation exponential mark.");
        }
        if (!any) throw new NumberFormatException("No digits found.");
        BigInteger v = new BigInteger(digits.toString());
        this.intVal = neg ? v.negate() : v;
        this.scale = sc - exp;
    }
    public BigDecimal(double d) {
        if (Double.isNaN(d) || Double.isInfinite(d)) throw new NumberFormatException("Infinite or NaN");
        long bits = Double.doubleToLongBits(d);
        int sign = (bits >> 63) == 0 ? 1 : -1;
        int e = (int) ((bits >> 52) & 0x7ffL);
        long m = e == 0 ? (bits & ((1L << 52) - 1)) << 1 : (bits & ((1L << 52) - 1)) | (1L << 52);
        e -= 1075;
        if (m == 0) { intVal = BigInteger.ZERO; scale = 0; return; }
        while ((m & 1) == 0) { m >>= 1; e++; }
        BigInteger v = BigInteger.valueOf(sign * m);
        if (e >= 0) { intVal = v.shiftLeft(e); scale = 0; }
        else { intVal = v.multiply(BigInteger.valueOf(5).pow(-e)); scale = -e; }
    }
    public BigDecimal(String s, MathContext mc) { this(new BigDecimal(s).round(mc)); }
    private BigDecimal(BigDecimal o) { this.intVal = o.intVal; this.scale = o.scale; }

    public static BigDecimal valueOf(long v) { return new BigDecimal(BigInteger.valueOf(v), 0); }
    public static BigDecimal valueOf(long v, int scale) { return new BigDecimal(BigInteger.valueOf(v), scale); }
    public static BigDecimal valueOf(double d) { return new BigDecimal(Double.toString(d)); }

    private static BigInteger tenPow(int n) { return BigInteger.TEN.pow(n); }

    public int scale() { return scale; }
    public int signum() { return intVal.signum(); }
    public BigInteger unscaledValue() { return intVal; }
    public int precision() {
        if (intVal.signum() == 0) return 1;
        return intVal.abs().toString().length();
    }
    public BigDecimal negate() { return new BigDecimal(intVal.negate(), scale); }
    public BigDecimal negate(MathContext mc) { return negate().round(mc); }
    public BigDecimal abs() { return intVal.signum() < 0 ? negate() : this; }
    public BigDecimal abs(MathContext mc) { return abs().round(mc); }
    public BigDecimal plus() { return this; }
    public BigDecimal plus(MathContext mc) { return round(mc); }

    private BigInteger scaled(int newScale) { return newScale == scale ? intVal : intVal.multiply(tenPow(newScale - scale)); }

    public BigDecimal add(BigDecimal o) {
        int s = Math.max(scale, o.scale);
        return new BigDecimal(scaled(s).add(o.scaled(s)), s);
    }
    public BigDecimal add(BigDecimal o, MathContext mc) { return add(o).round(mc); }
    public BigDecimal subtract(BigDecimal o) { return add(o.negate()); }
    public BigDecimal subtract(BigDecimal o, MathContext mc) { return subtract(o).round(mc); }
    public BigDecimal multiply(BigDecimal o) { return new BigDecimal(intVal.multiply(o.intVal), scale + o.scale); }
    public BigDecimal multiply(BigDecimal o, MathContext mc) { return multiply(o).round(mc); }

    /** n / d rounded to an integer by the mode */
    private static BigInteger divRound(BigInteger n, BigInteger d, RoundingMode mode) {
        BigInteger[] qr = n.divideAndRemainder(d);
        BigInteger q = qr[0], r = qr[1];
        if (r.signum() == 0) return q;
        int sign = n.signum() * d.signum();
        boolean inc;
        switch (mode) {
        case UP: inc = true; break;
        case DOWN: inc = false; break;
        case CEILING: inc = sign > 0; break;
        case FLOOR: inc = sign < 0; break;
        case UNNECESSARY: throw new ArithmeticException("Rounding necessary");
        default: {
            int c = r.abs().shiftLeft(1).compareTo(d.abs());
            if (c > 0) inc = true;
            else if (c < 0) inc = false;
            else if (mode == RoundingMode.HALF_UP) inc = true;
            else if (mode == RoundingMode.HALF_DOWN) inc = false;
            else inc = q.testBit(0);
        }
        }
        return inc ? q.add(BigInteger.valueOf(sign)) : q;
    }
    private static RoundingMode mode(int m) {
        RoundingMode[] v = RoundingMode.values();
        if (m < 0 || m >= v.length) throw new IllegalArgumentException("Invalid rounding mode");
        return v[m];
    }

    public BigDecimal divide(BigDecimal o, int newScale, RoundingMode mode) {
        if (o.intVal.signum() == 0) throw new ArithmeticException(intVal.signum() == 0 ? "Division undefined" : "Division by zero");
        // result = (a * 10^-sa) / (b * 10^-sb) at scale ns  =>  a * 10^(ns - sa + sb) / b
        int shift = newScale - scale + o.scale;
        BigInteger n = intVal, d = o.intVal;
        if (shift >= 0) n = n.multiply(tenPow(shift)); else d = d.multiply(tenPow(-shift));
        return new BigDecimal(divRound(n, d, mode), newScale);
    }
    public BigDecimal divide(BigDecimal o, int newScale, int mode) { return divide(o, newScale, mode(mode)); }
    public BigDecimal divide(BigDecimal o, RoundingMode mode) { return divide(o, scale, mode); }
    public BigDecimal divide(BigDecimal o, int mode) { return divide(o, scale, mode(mode)); }
    public BigDecimal divide(BigDecimal o) {
        if (o.intVal.signum() == 0) throw new ArithmeticException(intVal.signum() == 0 ? "Division undefined" : "Division by zero");
        int pref = scale - o.scale;
        if (intVal.signum() == 0) return new BigDecimal(BigInteger.ZERO, Math.max(Math.min(pref, Integer.MAX_VALUE), Integer.MIN_VALUE));
        // terminates only if the reduced denominator has just the factors 2 and 5
        BigInteger g = intVal.gcd(o.intVal);
        BigInteger den = o.intVal.divide(g).abs();
        int twos = den.getLowestSetBit();
        den = den.shiftRight(twos);
        int fives = 0;
        BigInteger five = BigInteger.valueOf(5);
        for (;;) { BigInteger[] qr = den.divideAndRemainder(five); if (qr[1].signum() != 0) break; den = qr[0]; fives++; }
        if (!den.equals(BigInteger.ONE)) throw new ArithmeticException("Non-terminating decimal expansion; no exact representable decimal result.");
        int extra = Math.max(twos, fives);
        BigDecimal q = divide(o, Math.max(pref, 0) + extra + Math.max(0, -pref), RoundingMode.UNNECESSARY);
        // reduce to the preferred scale where possible
        while (q.scale > pref) {
            BigInteger[] qr = q.intVal.divideAndRemainder(BigInteger.TEN);
            if (qr[1].signum() != 0) break;
            q = new BigDecimal(qr[0], q.scale - 1);
        }
        return q;
    }
    public BigDecimal divide(BigDecimal o, MathContext mc) {
        if (mc.precision == 0) return divide(o);
        if (o.intVal.signum() == 0) throw new ArithmeticException(intVal.signum() == 0 ? "Division undefined" : "Division by zero");
        int pref = scale - o.scale;
        if (intVal.signum() == 0) return new BigDecimal(BigInteger.ZERO, pref);
        // enough digits: precision + 3 beyond the leading digit, then round once via sticky remainder
        int pa = precision(), pb = o.precision();
        int ns = mc.precision + 3 + pb - pa + pref;
        BigInteger n = intVal, d = o.intVal;
        int shift = ns - scale + o.scale;
        if (shift >= 0) n = n.multiply(tenPow(shift)); else d = d.multiply(tenPow(-shift));
        BigInteger[] qr = n.divideAndRemainder(d);
        BigInteger q = qr[0];
        boolean exact = qr[1].signum() == 0;
        if (!exact) {                                    // sticky: make the last digit reflect inexactness
            q = q.multiply(BigInteger.TEN).add(BigInteger.valueOf(n.signum() * d.signum()));
            ns++;
        }
        BigDecimal r = new BigDecimal(q, ns).round(mc);
        while (exact && r.scale > pref) {
            BigInteger[] z = r.intVal.divideAndRemainder(BigInteger.TEN);
            if (z[1].signum() != 0) break;
            r = new BigDecimal(z[0], r.scale - 1);
        }
        return r;
    }
    public BigDecimal divideToIntegralValue(BigDecimal o) {
        if (o.intVal.signum() == 0) throw new ArithmeticException("Division by zero");
        BigDecimal q = divide(o, 0, RoundingMode.DOWN);
        int pref = scale - o.scale;
        if (pref > 0) q = q.setScale(pref);
        else if (pref < 0) { while (q.scale > pref) { BigInteger[] qr = q.intVal.divideAndRemainder(BigInteger.TEN); if (qr[1].signum() != 0) break; q = new BigDecimal(qr[0], q.scale - 1); } }
        return q;
    }
    public BigDecimal remainder(BigDecimal o) { return subtract(divideToIntegralValue(o).multiply(o)); }
    public BigDecimal[] divideAndRemainder(BigDecimal o) { BigDecimal q = divideToIntegralValue(o); return new BigDecimal[] { q, subtract(q.multiply(o)) }; }
    public BigDecimal pow(int n) {
        if (n < 0 || n > 999999999) throw new ArithmeticException("Invalid operation");
        return new BigDecimal(intVal.pow(n), scale * n);
    }
    public BigDecimal pow(int n, MathContext mc) { return pow(n).round(mc); }

    public BigDecimal setScale(int newScale, RoundingMode mode) {
        if (newScale == scale) return this;
        if (newScale > scale) return new BigDecimal(scaled(newScale), newScale);
        return new BigDecimal(divRound(intVal, tenPow(scale - newScale), mode), newScale);
    }
    public BigDecimal setScale(int newScale, int mode) { return setScale(newScale, mode(mode)); }
    public BigDecimal setScale(int newScale) { return setScale(newScale, RoundingMode.UNNECESSARY); }
    public BigDecimal round(MathContext mc) {
        if (mc.precision == 0) return this;
        int drop = precision() - mc.precision;
        if (drop <= 0) return this;
        BigDecimal r = new BigDecimal(divRound(intVal, tenPow(drop), mc.mode), scale - drop);
        if (r.precision() > mc.precision) r = new BigDecimal(divRound(r.intVal, BigInteger.TEN, mc.mode), r.scale - 1);
        return r;
    }
    public BigDecimal movePointLeft(int n) {
        if (n == 0) return this;
        BigDecimal r = new BigDecimal(intVal, scale + n);
        return r.scale < 0 ? r.setScale(0) : r;
    }
    public BigDecimal movePointRight(int n) {
        if (n == 0) return this;
        BigDecimal r = new BigDecimal(intVal, scale - n);
        return r.scale < 0 ? r.setScale(0) : r;
    }
    public BigDecimal scaleByPowerOfTen(int n) { return new BigDecimal(intVal, scale - n); }
    public BigDecimal stripTrailingZeros() {
        if (intVal.signum() == 0) return ZERO;
        BigInteger v = intVal;
        int s = scale;
        for (;;) {
            BigInteger[] qr = v.divideAndRemainder(BigInteger.TEN);
            if (qr[1].signum() != 0) break;
            v = qr[0]; s--;
        }
        return new BigDecimal(v, s);
    }
    public BigDecimal ulp() { return new BigDecimal(BigInteger.ONE, scale); }
    public BigDecimal min(BigDecimal o) { return compareTo(o) <= 0 ? this : o; }
    public BigDecimal max(BigDecimal o) { return compareTo(o) >= 0 ? this : o; }

    public int compareTo(BigDecimal o) {
        if (signum() != o.signum()) return signum() < o.signum() ? -1 : 1;
        int s = Math.max(scale, o.scale);
        return scaled(s).compareTo(o.scaled(s));
    }
    public boolean equals(Object x) { return x instanceof BigDecimal && ((BigDecimal) x).scale == scale && ((BigDecimal) x).intVal.equals(intVal); }
    public int hashCode() { return 31 * intVal.hashCode() + scale; }

    public BigInteger toBigInteger() { return setScale(0, RoundingMode.DOWN).intVal; }
    public BigInteger toBigIntegerExact() { return setScale(0, RoundingMode.UNNECESSARY).intVal; }
    public int intValue() { return toBigInteger().intValue(); }
    public long longValue() { return toBigInteger().longValue(); }
    public int intValueExact() { return toBigIntegerExact().intValueExact(); }
    public long longValueExact() { return toBigIntegerExact().longValueExact(); }
    public double doubleValue() { return Double.parseDouble(toString()); }
    public float floatValue() { return Float.parseFloat(toString()); }

    public String toString() {
        String digits = intVal.abs().toString();
        StringBuffer sb = new StringBuffer();
        if (intVal.signum() < 0) sb.append('-');
        if (scale == 0) return sb.append(digits).toString();
        long adjusted = -(long) scale + (digits.length() - 1);
        if (scale > 0 && adjusted >= -6) {
            int pad = scale - digits.length();
            if (pad >= 0) { sb.append("0."); for (int i = 0; i < pad; i++) sb.append('0'); sb.append(digits); }
            else { sb.append(digits.substring(0, -pad)); sb.append('.'); sb.append(digits.substring(-pad)); }
        } else {
            sb.append(digits.charAt(0));
            if (digits.length() > 1) { sb.append('.'); sb.append(digits.substring(1)); }
            if (adjusted != 0) { sb.append('E'); if (adjusted > 0) sb.append('+'); sb.append(adjusted); }
        }
        return sb.toString();
    }
    public String toEngineeringString() { return toString(); }
    public String toPlainString() {
        String digits = intVal.abs().toString();
        StringBuffer sb = new StringBuffer();
        if (intVal.signum() < 0) sb.append('-');
        if (scale <= 0) {
            sb.append(digits);
            if (intVal.signum() != 0) for (int i = 0; i < -scale; i++) sb.append('0');
        } else {
            int pad = scale - digits.length();
            if (pad >= 0) { sb.append("0."); for (int i = 0; i < pad; i++) sb.append('0'); sb.append(digits); }
            else { sb.append(digits.substring(0, -pad)); sb.append('.'); sb.append(digits.substring(-pad)); }
        }
        return sb.toString();
    }
}
