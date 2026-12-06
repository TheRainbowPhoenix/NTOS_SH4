import java.io.*;
import java.nio.*;
import java.nio.charset.*;
import java.nio.file.*;
import java.util.*;

public class T17Nio {
    public static void main(String[] args) throws Exception {
        ByteBuffer b = ByteBuffer.allocate(32);
        b.putInt(0x01020304).putShort((short) -2).put((byte) 7).putLong(0x1122334455667788L).putChar('Z').putDouble(2.5).putFloat(1.25f);
        System.out.println(b.position() + " " + b.remaining() + " " + b.hasRemaining());
        b.flip();
        System.out.println(b.limit() + " " + Integer.toHexString(b.getInt()) + " " + b.getShort() + " " + b.get() + " " + Long.toHexString(b.getLong()) + " " + b.getChar() + " " + b.getDouble() + " " + b.getFloat());
        b.clear(); b.order(ByteOrder.LITTLE_ENDIAN); b.putInt(1); System.out.println(Arrays.toString(Arrays.copyOf(b.array(), 4)) + " " + b.order());
        try { ByteBuffer.allocate(2).putInt(1); } catch (BufferOverflowException e) { System.out.println("overflow"); }
        try { ByteBuffer.allocate(2).getInt(); } catch (BufferUnderflowException e) { System.out.println("underflow"); }
        IntBuffer ib = IntBuffer.allocate(4); ib.put(5).put(6); ib.flip(); System.out.println(ib.get() + " " + ib.get() + " " + ib.hasRemaining());
        CharBuffer cb = CharBuffer.wrap("hello"); System.out.println(cb.length() + " " + cb.charAt(1) + " " + cb.subSequence(1, 3));
        ByteBuffer s = ByteBuffer.wrap(new byte[] { 1, 2, 3, 4, 5, 6 }); s.position(2); ByteBuffer sl = s.slice(); System.out.println(sl.remaining() + " " + sl.get(0) + " " + s.compareTo(sl) + " " + s.equals(sl));
        s.compact(); System.out.println(s.position() + " " + s.limit());

        String text = "héllo € 😀";
        byte[] u8 = text.getBytes(StandardCharsets.UTF_8);
        System.out.println(u8.length + " " + new String(u8, StandardCharsets.UTF_8).equals(text) + " " + text.getBytes("ISO-8859-1").length + " " + text.getBytes(StandardCharsets.UTF_16BE).length + " " + text.getBytes(StandardCharsets.UTF_16).length);
        System.out.println(new String(new byte[] { (byte) 0xe9 }, "ISO-8859-1") + " " + Charset.forName("utf-8").name() + " " + Charset.defaultCharset());
        try { "x".getBytes("NOPE"); } catch (UnsupportedEncodingException e) { System.out.println("UEE"); }
        ByteBuffer enc = StandardCharsets.UTF_8.encode("abcé"); System.out.println(enc.remaining() + " " + StandardCharsets.UTF_8.decode(enc));

        Path d = Paths.get("T17DIR");
        Files.createDirectories(d);
        Path f = d.resolve("a.txt");
        Files.write(f, Arrays.asList("one", "two", "three"));
        System.out.println(Files.exists(f) + " " + Files.size(f) + " " + Files.isDirectory(d) + " " + Files.readAllLines(f));
        Files.write(f, "tail\n".getBytes(), StandardOpenOption.APPEND);
        System.out.println(Files.readAllLines(f).size() + " " + new String(Files.readAllBytes(f)).length());
        Path g = d.resolve("b.txt");
        Files.copy(f, g); System.out.println(Files.exists(g));
        Files.move(g, d.resolve("c.txt"), StandardCopyOption.REPLACE_EXISTING);
        List<String> names = new ArrayList<String>();
        for (String p : d.toFile().list()) names.add(p);
        Collections.sort(names); System.out.println(names);
        try { Files.readAllBytes(d.resolve("zzz")); } catch (NoSuchFileException e) { System.out.println("NSFE"); }
        Files.delete(d.resolve("c.txt")); Files.delete(f); Files.delete(d);
        System.out.println(Files.exists(d) + " " + Paths.get("a", "b", "c.txt").getParent().getFileName() + " " + Paths.get("a/b/../c").normalize().getNameCount() + " " + Paths.get("x.txt").getFileName());
    }
}
