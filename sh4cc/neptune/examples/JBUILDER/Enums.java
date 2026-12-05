public class Enums {
    enum Color { RED, GREEN, BLUE; Color next() { return values()[(ordinal() + 1) % values().length]; } }
    public static void main(String[] args) {
        for (Color c : Color.values()) System.out.println(c + " " + c.ordinal() + " -> " + c.next() + " " + c.name());
        Color c = Color.valueOf("GREEN");
        switch (c) { case RED: System.out.println("r"); break; case GREEN: System.out.println("g"); break; default: System.out.println("?"); }
        System.out.println(c == Color.GREEN);
        System.out.println(c.compareTo(Color.BLUE));
    }
}
