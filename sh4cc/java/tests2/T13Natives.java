public class T13Natives {
  public static void main(String[] a) throws Exception {
    System.out.println(Integer.numberOfLeadingZeros(1)+" "+Integer.numberOfTrailingZeros(8)+" "+Integer.highestOneBit(100)+" "+Integer.reverse(1)+" "+Integer.rotateLeft(0x80000001,1));
    System.out.println(Long.bitCount(-1L)+" "+Long.numberOfLeadingZeros(1L)+" "+Long.toBinaryString(10L)+" "+Long.toOctalString(64L)+" "+Long.parseLong("-ff",16)+" "+Long.parseLong("123456789012"));
    System.out.println(new Integer("42")+" "+new Long("99999999999")+" "+new Double("2.5")+" "+new Float("1.5")+" "+new Float(2.0));
    System.out.println(Double.isInfinite(1/0.0)+" "+Double.valueOf(3.7).longValue()+" "+Double.valueOf(1.5).compareTo(2.5)+" "+Float.valueOf(1f).compareTo(2f));
    System.out.println(Math.signum(-3.2)+" "+Math.toRadians(180)+" "+Math.toDegrees(Math.PI)+" "+Math.ulp(1.0)+" "+Math.ulp(1e300));
    System.out.println(Math.floorDiv(-7,2)+" "+Math.floorMod(-7,2)+" "+Math.floorDiv(-7L,2L)+" "+Math.floorMod(-7L,3L));
    System.out.println(Math.sinh(1)+" "+Math.floor(Math.cosh(1)*1000)+" "+Math.tanh(0.5)+" "+Math.expm1(0.1)+" "+Math.log1p(0.1));
    Thread t=new Thread("worker"); System.out.println(t.getName()+" "+new Thread().getName());
    try { throw new RuntimeException("x"); } catch (Exception e) { java.io.StringWriter sw=new java.io.StringWriter(); e.printStackTrace(new java.io.PrintWriter(sw)); System.out.println(sw.toString().split("\n")[0]); }
  }
}
