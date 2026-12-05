public class T03Enums {
    enum Planet {
        MERCURY(3.303e+23, 2.4397e6), EARTH(5.976e+24, 6.37814e6);
        private final double mass, radius;
        Planet(double mass, double radius) { this.mass = mass; this.radius = radius; }
        double gravity() { return 6.67300E-11 * mass / (radius * radius); }
    }
    enum Dir { N, E, S, W;
        Dir turn() { return values()[(ordinal() + 1) % 4]; }
        static Dir parse(char c) { for (Dir d : values()) if (d.name().charAt(0) == c) return d; return null; }
    }
    static String name(Dir d) {
        switch (d) {
            case N: return "north";
            case S: return "south";
            default: return "side";
        }
    }
    public static void main(String[] args) {
        for (Planet p : Planet.values()) System.out.println(p + " " + p.ordinal() + " " + (int) p.gravity());
        Dir d = Dir.N;
        for (int i = 0; i < 5; i++) { System.out.print(d + ":" + name(d) + " "); d = d.turn(); }
        System.out.println();
        System.out.println(Dir.parse('S') + " " + Dir.valueOf("W") + " " + Dir.parse('x'));
        System.out.println(Dir.E.compareTo(Dir.W) + " " + (Dir.E == Dir.valueOf("E")) + " " + Dir.values().length);
        try { Dir.valueOf("Q"); } catch (IllegalArgumentException e) { System.out.println(e.getMessage()); }
    }
}
