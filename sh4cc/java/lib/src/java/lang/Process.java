package java.lang;

import java.io.InputStream;
import java.io.OutputStream;

public abstract class Process {
    public Process() { }
    public abstract OutputStream getOutputStream();
    public abstract InputStream getInputStream();
    public abstract InputStream getErrorStream();
    public abstract int waitFor() throws InterruptedException;
    public abstract int exitValue();
    public abstract void destroy();
    public Process destroyForcibly() { destroy(); return this; }
    public boolean isAlive() { try { exitValue(); return false; } catch (IllegalThreadStateException e) { return true; } }
    public boolean waitFor(long timeout, java.util.concurrent.TimeUnit unit) throws InterruptedException {
        long end = System.currentTimeMillis() + unit.toMillis(timeout);
        for (;;) {
            if (!isAlive()) return true;
            if (System.currentTimeMillis() >= end) return false;
            Thread.sleep(20);
        }
    }
}
