package java.net;
import java.io.IOException;
/**
 * The native half of java.net: the VM binds these to BSD sockets (PC build) or to the net.sys driver (Neptune).
 * They are non-blocking underneath; the blocking, the timeouts (0 = wait forever) and the codes below are handled
 * in the VM. Addresses are the 32 bits of an IPv4 address in an int. Not for application use.
 */
public final class Net {
    private Net() { }
    public static final int AGAIN = -1, ERR = -2, REFUSED = -3, UNREACH = -4, INUSE = -5, RESET = -6, BADSOCK = -7,
        NOMEM = -8, TIMEDOUT = -9, NOHOST = -10, NOTCONN = -11, INVAL = -12;
    public static final int TCP = 1, UDP = 2;
    public static native int socket(int kind);
    public static native int bind(int s, int ip, int port);
    public static native int listen(int s, int backlog);
    public static native int connect(int s, int ip, int port, int timeoutMs);
    public static native int accept(int s, int timeoutMs, int[] peer);
    /** bytes read, 0 at the end of the stream (len &gt; 0), or a negative code */
    public static native int read(int s, byte[] b, int off, int len, int timeoutMs);
    public static native int write(int s, byte[] b, int off, int len);
    public static native int sendto(int s, byte[] b, int off, int len, int ip, int port);
    public static native int recvfrom(int s, byte[] b, int off, int len, int timeoutMs, int[] from);
    public static native int available(int s);
    public static native int shutdown(int s);
    public static native int close(int s);
    /** local ip, local port, peer ip, peer port */
    public static native int info(int s, int[] out);
    public static native int resolve(String host, int timeoutMs, int[] ip);
    /** link up, our ip, dns server, link device present */
    public static native int status(int[] out);
    public static native int config(int local, int peer, int dns);
    public static native int ping(int ip, int seq);
    public static native int millis();

    static int ip(byte[] a) { return (a[0] & 255) << 24 | (a[1] & 255) << 16 | (a[2] & 255) << 8 | (a[3] & 255); }
    static byte[] bytes(int ip) { return new byte[] { (byte) (ip >>> 24), (byte) (ip >>> 16), (byte) (ip >>> 8), (byte) ip }; }
    static String dotted(int ip) { return ((ip >>> 24) & 255) + "." + ((ip >>> 16) & 255) + "." + ((ip >>> 8) & 255) + "." + (ip & 255); }
    /** the exception for a negative result; what is the text a timeout reports ("Read timed out") */
    static IOException error(int code, String what) {
        if (code == TIMEDOUT) return new SocketTimeoutException(what);
        return serror(code, what);
    }
    static SocketException serror(int code, String what) {
        switch (code) {
        case REFUSED: return new ConnectException("Connection refused");
        case UNREACH: return new NoRouteToHostException("Network is unreachable");
        case TIMEDOUT: return new SocketException(what);
        case INUSE: return new BindException("Address already in use");
        case RESET: return new SocketException("Connection reset");
        case BADSOCK: return new SocketException("Socket closed");
        case NOTCONN: return new SocketException("Socket is not connected");
        case NOHOST: return new SocketException("Unknown host: " + what);
        case INVAL: return new SocketException("Invalid argument or message too long");
        case NOMEM: return new SocketException("No buffer space available (maximum connections reached?)");
        default: return new SocketException("Socket error " + code);
        }
    }
}
