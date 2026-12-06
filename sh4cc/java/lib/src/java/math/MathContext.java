package java.math;
public final class MathContext {
    public static final MathContext UNLIMITED = new MathContext(0, RoundingMode.HALF_UP);
    public static final MathContext DECIMAL32 = new MathContext(7, RoundingMode.HALF_EVEN);
    public static final MathContext DECIMAL64 = new MathContext(16, RoundingMode.HALF_EVEN);
    public static final MathContext DECIMAL128 = new MathContext(34, RoundingMode.HALF_EVEN);
    final int precision;
    final RoundingMode mode;
    public MathContext(int precision) { this(precision, RoundingMode.HALF_UP); }
    public MathContext(int precision, RoundingMode mode) {
        if (precision < 0) throw new IllegalArgumentException("Digits < 0");
        if (mode == null) throw new NullPointerException("null RoundingMode");
        this.precision = precision; this.mode = mode;
    }
    public int getPrecision() { return precision; }
    public RoundingMode getRoundingMode() { return mode; }
    public boolean equals(Object o) { return o instanceof MathContext && ((MathContext) o).precision == precision && ((MathContext) o).mode == mode; }
    public int hashCode() { return precision + mode.hashCode() * 59; }
    public String toString() { return "precision=" + precision + " roundingMode=" + mode; }
}
