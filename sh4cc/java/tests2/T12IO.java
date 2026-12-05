import java.io.*;
import java.util.*;
public class T12IO {
    public static void main(String[] args) throws Exception {
        StringWriter sw = new StringWriter(); PrintWriter pw = new PrintWriter(sw);
        pw.println("hello"); pw.print(42); pw.print(' '); pw.print(3.5); pw.println(true); pw.flush();
        System.out.print(sw.toString());
        ByteArrayOutputStream bo = new ByteArrayOutputStream(); DataOutputStream dos = new DataOutputStream(bo);
        dos.writeInt(-123456); dos.writeLong(1234567890123L); dos.writeUTF("héllo €"); dos.writeDouble(2.5); dos.writeBoolean(true); dos.close();
        byte[] data = bo.toByteArray(); System.out.println(data.length);
        DataInputStream dis = new DataInputStream(new ByteArrayInputStream(data));
        System.out.println(dis.readInt() + " " + dis.readLong() + " " + dis.readUTF() + " " + dis.readDouble() + " " + dis.readBoolean());
        BufferedReader br = new BufferedReader(new StringReader("line one\nline two\r\nlast"));
        String l; int n = 0; while ((l = br.readLine()) != null) System.out.println(++n + ":" + l);
        File dir = new File("t12tmp"); dir.mkdir();
        File f = new File(dir, "a.txt");
        FileWriter fw = new FileWriter(f); fw.write("first line\nsecond é€ line\n"); fw.close();
        System.out.println(f.exists() + " " + f.length() + " " + f.isFile() + " " + dir.isDirectory() + " " + f.getName() + " " + f.getParent());
        BufferedReader fr = new BufferedReader(new FileReader(f)); System.out.println(fr.readLine() + "|" + fr.readLine() + "|" + fr.readLine()); fr.close();
        FileOutputStream fo = new FileOutputStream(f, true); fo.write("appended".getBytes()); fo.close();
        FileInputStream fi = new FileInputStream(f); byte[] buf = new byte[100]; int k = fi.read(buf); fi.close(); System.out.println(k + " " + new String(buf, 0, k).replace('\n', '/'));
        String[] names = dir.list(); System.out.println(names.length + " " + names[0]);
        System.out.println(f.delete() + " " + f.exists() + " " + dir.delete());
        try { new FileInputStream("nonexistent.txt"); } catch (FileNotFoundException e) { System.out.println("FNF " + e.getMessage()); }
        Scanner sc = new Scanner("12 abc 3.5\nrest of line\nnext");
        System.out.println(sc.nextInt() + " " + sc.next() + " " + sc.nextDouble() + "[" + sc.nextLine() + "][" + sc.nextLine() + "]" + sc.hasNextLine() + sc.next() + sc.hasNext());
        OutputStreamWriter ow = new OutputStreamWriter(System.out); ow.write("via writer €\n"); ow.flush();
        PrintWriter p2 = new PrintWriter(System.out, true); p2.println("autoflush"); 
        BufferedWriter bw = new BufferedWriter(new OutputStreamWriter(System.out)); bw.write("buffered"); bw.newLine(); bw.flush();
        System.out.write('X'); System.out.write("YZ\n".getBytes(), 0, 3);
        InputStream in = System.in; int c = in.read(); System.out.println("stdin first byte " + c);
        BufferedReader sin = new BufferedReader(new InputStreamReader(System.in)); System.out.println("[" + sin.readLine() + "][" + sin.readLine() + "]");
    }
}
