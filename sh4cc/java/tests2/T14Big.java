import java.math.*;
public class T14Big {
    public static void main(String[] args) {
        BigInteger f = BigInteger.ONE;
        for (int i = 2; i <= 40; i++) f = f.multiply(BigInteger.valueOf(i));
        System.out.println("40! = " + f);
        System.out.println("hex " + f.toString(16));
        BigInteger p = new BigInteger("170141183460469231731687303715884105727");
        System.out.println(p.isProbablePrime(20) + " " + p.bitLength());
        System.out.println(f.divide(p) + " " + f.mod(p));
        System.out.println(BigInteger.valueOf(3).modPow(BigInteger.valueOf(200), p));
        System.out.println(f.negate().shiftRight(5) + " " + f.and(p).or(BigInteger.TEN).xor(BigInteger.ONE));
        System.out.println(f.bitCount() + " " + f.gcd(p.subtract(BigInteger.ONE)) + " " + f.doubleValue());
        BigDecimal a = new BigDecimal("1234.5678"), b = new BigDecimal("3");
        System.out.println(a.add(b) + " " + a.subtract(b) + " " + a.multiply(b));
        System.out.println(a.divide(b, 10, RoundingMode.HALF_UP) + " " + a.divide(b, new MathContext(12)));
        System.out.println(a.setScale(2, RoundingMode.HALF_EVEN) + " " + new BigDecimal("1E+3").toPlainString() + " " + new BigDecimal("0.000000123"));
        System.out.println(new BigDecimal(0.1) + " " + BigDecimal.valueOf(2.5).pow(5) + " " + new BigDecimal("100").divide(new BigDecimal("8")));
        try { BigDecimal.ONE.divide(b); } catch (ArithmeticException e) { System.out.println("AE " + e.getMessage()); }
        System.out.println(a.compareTo(b) + " " + a.negate().abs().equals(a) + " " + a.stripTrailingZeros() + " " + a.toBigInteger());
    }
}
