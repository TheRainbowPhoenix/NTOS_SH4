public class Strings {
    static String classify(String s) {
        switch (s) {
            case "apple": return "fruit";
            case "carrot": return "vegetable";
            case "": return "empty";
            default: return "unknown";
        }
    }
    static int sw(int k) {
        switch (k) { case 1: return 10; case 2: return 20; case 3: return 30; case 4: return 40; default: return -1; }
    }
    static int sparse(int k) {
        switch (k) { case -100: return 1; case 7: return 2; case 1000: return 3; case 123456: return 4; default: return 0; }
    }
    public static void main(String[] args) {
        String s = "Hello, World";
        System.out.println(s.length() + " " + s.charAt(4) + " " + s.indexOf("World") + " " + s.indexOf('o') + " " + s.lastIndexOf('o'));
        System.out.println(s.substring(7) + "|" + s.substring(0, 5) + "|" + s.toUpperCase() + "|" + s.toLowerCase());
        System.out.println(s.replace('l', 'L') + " " + s.contains("lo, W") + " " + s.startsWith("Hell") + " " + s.endsWith("x"));
        System.out.println("  trim me  ".trim() + "|" + "a,b,,c".split(",").length);
        System.out.println("abc".compareTo("abd") + " " + "b".compareTo("a") + " " + "abc".equals("ab" + "c") + " " + "ABC".equalsIgnoreCase("abc"));
        System.out.println("hash " + "hello".hashCode() + " " + "".hashCode() + " " + "The quick brown fox".hashCode());
        StringBuilder sb = new StringBuilder();
        for (int i = 0; i < 20; i++) sb.append(i).append(',');
        sb.setLength(sb.length() - 1);
        System.out.println(sb.toString());
        System.out.println(new StringBuilder("racecar!").reverse() + " " + sb.length() + " " + sb.charAt(3));
        sb = new StringBuilder("0123456789");
        sb.insert(3, "abc").deleteCharAt(0).append(true).append('c').append(2.5).append(10L).append((Object) null);
        System.out.println(sb);
        for (String w : new String[] {"apple", "carrot", "", "x"}) System.out.print(classify(w) + " ");
        System.out.println();
        for (int k = 0; k < 6; k++) System.out.print(sw(k) + " ");
        for (int k : new int[] {-100, 7, 1000, 123456, 5}) System.out.print(sparse(k) + " ");
        System.out.println();
        Integer a = 127, b = 127, c = 128, d = 128;
        System.out.println((a == b) + " " + (c == d) + " " + c.equals(d) + " " + (a + c));
        Integer boxed = 5;
        int unboxed = boxed + 10;
        Long L = 5L;
        Double D = 2.5;
        System.out.println(unboxed + " " + L + " " + D + " " + (D * 2) + " " + Character.valueOf('z') + " " + Boolean.TRUE);
        String multi = "line1\nline2\ttab é中";
        System.out.println(multi.length() + " " + (int) multi.charAt(multi.length() - 1));
        String t = "";
        for (int i = 0; i < 50; i++) t += i % 10;
        System.out.println(t);
        System.out.println(String.valueOf(3.5) + String.valueOf(true) + String.valueOf('x') + String.valueOf(42L) + Integer.valueOf(9));
        char[] cs = {'J', 'a', 'v', 'a'};
        System.out.println(cs);

    }
}
