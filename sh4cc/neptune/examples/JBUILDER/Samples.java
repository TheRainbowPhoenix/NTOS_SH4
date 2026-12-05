// Samples: the sample project of JB32.  Open SAMPLES.PRJ and press F8 (Run).
// It runs the small programs of this folder one after the other (they are the cpjvm-rs examples).
public class Samples {
    static void banner(String s) { System.out.println("=== " + s + " ==="); }
    public static void main(String[] args) {
        banner("Hello");      Hello.main(args);
        banner("Arith");      Arith.main(args);
        banner("ArraysTest"); ArraysTest.main(args);
        banner("Enums");      Enums.main(args);
        banner("Exceptions"); Exceptions.main(args);
        banner("Objects");    Objects.main(args);
        banner("Strings");    Strings.main(args);
    }
}
