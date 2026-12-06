package java.lang;

import java.io.File;
import java.io.IOException;
import java.io.InputStream;
import java.io.OutputStream;
import java.util.ArrayList;
import java.util.HashMap;
import java.util.List;
import java.util.Map;

/**
 * Starts programs.  Neptune runs every program as its own process, so several can run at once.  A child's standard
 * output and error go to one file (the "> file" of its command line): getInputStream reads that file as it grows,
 * getErrorStream is empty, and a child cannot be given standard input (getOutputStream discards what is written).
 */
public final class ProcessBuilder {
    private List<String> command;
    private File dir;
    private boolean mergeErr;
    private File outFile;
    private boolean inherit;
    private Map<String, String> env = new HashMap<String, String>();
    private static int counter;

    public static class Redirect {
        final File file; final int kind;
        Redirect(File f, int k) { file = f; kind = k; }
        public static final Redirect INHERIT = new Redirect(null, 1);
        public static final Redirect PIPE = new Redirect(null, 0);
        public static Redirect to(File f) { return new Redirect(f, 2); }
        public File file() { return file; }
    }

    public ProcessBuilder(List<String> command) { this.command = new ArrayList<String>(command); }
    public ProcessBuilder(String... command) { this.command = new ArrayList<String>(); for (int i = 0; i < command.length; i++) this.command.add(command[i]); }
    public ProcessBuilder command(List<String> c) { command = new ArrayList<String>(c); return this; }
    public ProcessBuilder command(String... c) { command = new ArrayList<String>(); for (int i = 0; i < c.length; i++) command.add(c[i]); return this; }
    public List<String> command() { return command; }
    public ProcessBuilder directory(File d) { dir = d; return this; }
    public File directory() { return dir; }
    public Map<String, String> environment() { return env; }
    public ProcessBuilder redirectErrorStream(boolean b) { mergeErr = b; return this; }
    public boolean redirectErrorStream() { return mergeErr; }
    public ProcessBuilder redirectOutput(File f) { outFile = f; return this; }
    public ProcessBuilder redirectOutput(Redirect r) { if (r.kind == 2) outFile = r.file; else outFile = null; return this; }
    public ProcessBuilder redirectError(Redirect r) { return this; }
    public ProcessBuilder redirectInput(Redirect r) { return this; }
    public ProcessBuilder inheritIO() { return this; }

    /** where a program name leads: the name as given, NAME.EXE, or the system's \TC\BIN */
    static String resolve(String prog) {
        if (new File(prog).isFile()) return prog;
        if (prog.indexOf('.') < 0) {
            if (new File(prog + ".EXE").isFile()) return prog + ".EXE";
            if (new File(prog + ".exe").isFile()) return prog + ".exe";
        }
        String[] dirs = { "\\TC\\BIN\\", "C:\\TC\\BIN\\" };
        String name = prog.indexOf('.') < 0 ? prog + ".EXE" : prog;
        for (int i = 0; i < dirs.length; i++) if (new File(dirs[i] + name).isFile()) return dirs[i] + name;
        return prog;
    }

    public Process start() throws IOException {
        if (command == null || command.size() == 0) throw new IndexOutOfBoundsException();
        String[] argv = new String[command.size()];
        for (int i = 0; i < argv.length; i++) {
            argv[i] = command.get(i);
            if (argv[i] == null) throw new NullPointerException();
        }
        argv[0] = resolve(argv[0]);
        String capture;
        boolean temp = outFile == null;
        if (temp) capture = "JP" + (1000 + (counter++ % 9000)) + ".TMP"; else capture = outFile.getPath();
        int h = Jvm.spawn(argv, capture);
        if (h < 0) throw new IOException("Cannot run program \"" + command.get(0) + "\": program not found or cannot start");
        return new Child(h, capture, temp, outFile != null);
    }

    static Process execArray(String[] cmd) throws IOException { return new ProcessBuilder(cmd).start(); }
    static Process execLine(String line) throws IOException {
        ArrayList<String> w = new ArrayList<String>();
        StringBuffer cur = new StringBuffer();
        boolean q = false, any = false;
        for (int i = 0; i < line.length(); i++) {
            char c = line.charAt(i);
            if (c == '"') { q = !q; any = true; }
            else if ((c == ' ' || c == '\t') && !q) { if (cur.length() > 0 || any) w.add(cur.toString()); cur.setLength(0); any = false; }
            else cur.append(c);
        }
        if (cur.length() > 0 || any) w.add(cur.toString());
        return new ProcessBuilder(w).start();
    }

    private static final class Child extends Process {
        private final int h; private final String file; private final boolean temp, toFile;
        private int code; private boolean done;
        Child(int h, String file, boolean temp, boolean toFile) { this.h = h; this.file = file; this.temp = temp; this.toFile = toFile; }
        private boolean poll(boolean wait) {
            if (done) return true;
            int c = Jvm.pollExit(h, wait);
            if (c == -2000000) return false;
            code = c; done = true;
            return true;
        }
        public int waitFor() { poll(true); return code; }
        public int exitValue() { if (!poll(false)) throw new IllegalThreadStateException("process hasn't exited"); return code; }
        public boolean isAlive() { return !poll(false); }
        public void destroy() { if (!done) { Jvm.kill(h); poll(true); } }
        public OutputStream getOutputStream() {
            return new OutputStream() { public void write(int b) { } };
        }
        public InputStream getErrorStream() {
            return new InputStream() { public int read() { return -1; } };
        }
        public InputStream getInputStream() {
            if (toFile) return new InputStream() { public int read() { return -1; } };
            final Child self = this;
            return new InputStream() {
                private InputStream in;
                private boolean eof;
                public int read() throws IOException {
                    byte[] b = new byte[1];
                    int n = read(b, 0, 1);
                    return n < 0 ? -1 : b[0] & 0xff;
                }
                public int read(byte[] b, int off, int len) throws IOException {
                    if (len == 0) return 0;
                    for (;;) {
                        if (eof) return -1;
                        if (in == null) { try { in = new java.io.FileInputStream(file); } catch (IOException e) { in = null; } }
                        if (in != null) {
                            int n = in.read(b, off, len);
                            if (n > 0) return n;
                        }
                        if (self.poll(false)) {                 // exited: whatever it wrote is complete now
                            if (in != null) { int n = in.read(b, off, len); if (n > 0) return n; }
                            eof = true;
                            return -1;
                        }
                        try { Thread.sleep(20); } catch (InterruptedException e) { return -1; }
                    }
                }
                public int available() { return 0; }
                public void close() throws IOException { if (in != null) in.close(); }
            };
        }
        protected void finalize() { }
    }
}
