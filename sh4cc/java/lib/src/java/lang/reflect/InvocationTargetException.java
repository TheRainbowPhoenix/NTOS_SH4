package java.lang.reflect;
public class InvocationTargetException extends Exception {
    private final Throwable target;
    protected InvocationTargetException() { super((Throwable) null); target = null; }
    public InvocationTargetException(Throwable t) { super(t); target = t; }
    public InvocationTargetException(Throwable t, String s) { super(s, t); target = t; }
    public Throwable getTargetException() { return target; }
    public Throwable getCause() { return target; }
}
