public class T09Math {
    static void p(String n, double a, double r) { System.out.println(n + " " + a + " " + r); }
    static void p2(String n, double a, double b, double r) { System.out.println(n + " " + a + " " + b + " " + r); }
    public static void main(String[] args) {
        double[] xs = { 0.0, 0.1, 0.5, 1.0, 1.5, 2.0, 3.14159, 10.0, 100.5, -0.7, -3.0, -50.25, 1e-5, 12345.678, 0.9999, 7.0, 1e6 };
        for (int i = 0; i < xs.length; i++) {
            double x = xs[i];
            p("sin", x, Math.sin(x)); p("cos", x, Math.cos(x)); p("tan", x, Math.tan(x));
            p("atan", x, Math.atan(x)); p("exp", x < 300 ? x : 1.0, Math.exp(x < 300 ? x : 1.0));
            if (x > 0) { p("log", x, Math.log(x)); p("log10", x, Math.log10(x)); p("sqrt", x, Math.sqrt(x)); }
            p("cbrt", x, Math.cbrt(x)); p("rint", x, Math.rint(x));
            if (x >= -1 && x <= 1) { p("asin", x, Math.asin(x)); p("acos", x, Math.acos(x)); }
        }
        p("rint", 2.5, Math.rint(2.5)); p("rint", 3.5, Math.rint(3.5)); p("rint", -2.5, Math.rint(-2.5)); p("rint", 0.5, Math.rint(0.5));
        p("log10", 1000.0, Math.log10(1000.0)); p("log10", 1e-3, Math.log10(1e-3)); p("cbrt", 27.0, Math.cbrt(27.0)); p("cbrt", -8.0, Math.cbrt(-8.0));
        double[][] pp = { {2,10},{2,0.5},{10,-2},{3,3},{1.5,2.5},{0.5,8},{2,-1.5},{-2,3},{-2,2},{9,0.5},{100,0.25},{7,1},{5,0},{2,100},{1.0001,10000},{-2,101},{-3,70},{-2,100.5},{2,70},{10,30} };
        for (int i = 0; i < pp.length; i++) p2("pow", pp[i][0], pp[i][1], Math.pow(pp[i][0], pp[i][1]));
        double[][] aa = { {1,1},{1,-1},{-1,1},{-1,-1},{0,1},{0,-1},{1,0},{-1,0},{3,4},{-3,4},{0.001,100},{5,0.2} };
        for (int i = 0; i < aa.length; i++) { p2("atan2", aa[i][0], aa[i][1], Math.atan2(aa[i][0], aa[i][1])); p2("hypot", aa[i][0], aa[i][1], Math.sqrt(aa[i][0]*aa[i][0]+aa[i][1]*aa[i][1])); }
        System.out.println("nan " + Math.sin(Double.POSITIVE_INFINITY) + " " + Math.log(-1.0) + " " + Math.exp(1000.0) + " " + Math.exp(-1000.0) + " " + Math.log(0.0) + " " + Math.pow(-8.0, 1.0/3));
        double r = Math.random(); System.out.println("rand " + (r >= 0 && r < 1));
    }
}
