import java.io.*;
import java.util.*;

public class T16Proc {
    public static void main(String[] args) throws Exception {
        Process p = new ProcessBuilder("echo", "hello world").start();
        BufferedReader r = new BufferedReader(new InputStreamReader(p.getInputStream()));
        String line;
        while ((line = r.readLine()) != null) System.out.println("out: " + line);
        System.out.println("exit " + p.waitFor() + " " + p.exitValue() + " " + p.isAlive());
        Process q = Runtime.getRuntime().exec(new String[] { "echo", "from", "runtime" });
        r = new BufferedReader(new InputStreamReader(q.getInputStream()));
        System.out.println(r.readLine() + " " + q.waitFor());
        System.out.println("done");
    }
}
