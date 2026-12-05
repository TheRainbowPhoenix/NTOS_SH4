public class T07EnumBody {
    enum Op {
        ADD("+") { int apply(int a, int b) { return a + b; } },
        SUB("-") { int apply(int a, int b) { return a - b; } },
        MUL("*") {
            int apply(int a, int b) { return a * b; }
            String describe() { return "times"; }
        };
        private final String sym;
        private Op(String sym) { this.sym = sym; }
        abstract int apply(int a, int b);
        String describe() { return "op " + sym; }
        String sym() { return sym; }
    }
    enum Level { LOW, HIGH { String tag() { return "!"; } }; String tag() { return "."; } }
    public static void main(String[] args) {
        Op[] ops = Op.values();
        for (int i = 0; i < ops.length; i++) {
            Op o = ops[i];
            System.out.println(o + " " + o.sym() + " " + o.apply(6, 3) + " " + o.describe() + " " + o.ordinal());
        }
        System.out.println(Op.valueOf("MUL").apply(7, 7));
        System.out.println(Level.LOW.tag() + Level.HIGH.tag());
        Op x = Op.SUB;
        switch (x) { case ADD: System.out.println("add"); break; case SUB: System.out.println("sub"); break; default: System.out.println("?"); }
    }
}
