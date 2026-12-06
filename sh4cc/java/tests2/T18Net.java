import java.io.*;
import java.net.*;
import java.util.*;

/* java.net over loopback; one thread, so every blocking step is arranged to find its data already there */
public class T18Net {
    static void p(Object o) { System.out.println(o); }
    public static void main(String[] args) throws Exception {
        InetAddress lo = InetAddress.getByName("127.0.0.1");
        p(lo + " " + lo.getHostAddress() + " " + lo.isLoopbackAddress() + " " + lo.isSiteLocalAddress() + " " + lo.getHostName().length());
        p(InetAddress.getByName("10.1.2.3").isSiteLocalAddress() + " " + InetAddress.getByName("172.20.0.1").isSiteLocalAddress() + " " + InetAddress.getByName("192.169.0.1").isSiteLocalAddress());
        p(Arrays.toString(InetAddress.getByAddress(new byte[] { (byte) 192, (byte) 168, 0, 7 }).getAddress()) + " " + InetAddress.getByAddress("box", new byte[] { 1, 2, 3, 4 }));
        p(InetAddress.getLoopbackAddress() + " " + lo.equals(InetAddress.getByName("127.0.0.1")) + " " + (lo.hashCode() == InetAddress.getByName("127.0.0.1").hashCode()));
        try { InetAddress.getByName("1.2.3.256x"); p("no"); } catch (UnknownHostException e) { p("UHE"); }
        InetSocketAddress isa = new InetSocketAddress(lo, 80);
        p(isa.getAddress() + " " + isa.getPort() + " " + isa.isUnresolved() + " " + new InetSocketAddress(8080));
        p(InetSocketAddress.createUnresolved("example.test", 9).getHostName() + " " + InetSocketAddress.createUnresolved("example.test", 9).isUnresolved());
        try { new InetSocketAddress(70000); } catch (IllegalArgumentException e) { p(e.getMessage()); }

        ServerSocket ss = new ServerSocket(0);
        int port = ss.getLocalPort();
        p((port > 0) + " " + ss.isBound() + " " + ss.isClosed());
        Socket c = new Socket("127.0.0.1", port);
        p(c.isConnected() + " " + c.isBound() + " " + (c.getPort() == port) + " " + c.getInetAddress() + " " + (c.getLocalPort() > 0));
        Socket s = ss.accept();
        p((s.getLocalPort() == port) + " " + s.getInetAddress() + " " + (s.getPort() == c.getLocalPort()));
        OutputStream co = c.getOutputStream();
        co.write("hello server\n".getBytes());
        BufferedReader sr = new BufferedReader(new InputStreamReader(s.getInputStream()));
        p(sr.readLine());
        s.getOutputStream().write("hello client\n".getBytes());
        BufferedReader cr = new BufferedReader(new InputStreamReader(c.getInputStream()));
        p(cr.readLine());
        byte[] big = new byte[50000];
        for (int i = 0; i < big.length; i++) big[i] = (byte) (i * 31 + (i >> 8));
        /* a loopback buffer holds a few KB: send in small slices, reading as we go (one thread: a blocked write cannot drain the reader) */
        int sent = 0, got = 0;
        byte[] in = new byte[big.length];
        c.setSoTimeout(5000); s.setSoTimeout(5000);
        InputStream si = s.getInputStream();
        while (got < big.length) {
            if (sent < big.length) { int k = Math.min(256, big.length - sent); co.write(big, sent, k); sent += k; }
            int avail = si.available();
            if (avail > 0) { int r = si.read(in, got, Math.min(avail, in.length - got)); got += r; }
        }
        p(got + " " + Arrays.equals(big, in));
        c.setSoTimeout(100);
        try { c.getInputStream().read(); p("no"); } catch (SocketTimeoutException e) { p("timeout: " + e.getMessage()); }
        p(c.getSoTimeout() + " " + c.getTcpNoDelay() + " " + c.getKeepAlive());
        c.shutdownOutput();
        p(si.read() + " " + c.isOutputShutdown() + " " + c.isInputShutdown());
        try { c.getOutputStream(); } catch (SocketException e) { p(e.getMessage()); }
        s.close();
        p(c.getInputStream().read());
        c.close(); ss.close();
        p(c.isClosed() + " " + ss.isClosed());
        try { c.getInputStream(); } catch (SocketException e) { p(e.getMessage()); }
        try { ss.accept(); } catch (SocketException e) { p(e.getMessage()); }
        /* a port nobody listens on */
        ServerSocket tmp = new ServerSocket(0);
        int dead = tmp.getLocalPort();
        tmp.close();
        try { new Socket("127.0.0.1", dead); p("no"); } catch (ConnectException e) { p("refused: " + e.getMessage().startsWith("Connection refused")); }
        ServerSocket t2 = new ServerSocket(0);
        t2.setSoTimeout(100);
        try { t2.accept(); } catch (SocketTimeoutException e) { p(e.getMessage()); }
        try { new ServerSocket(t2.getLocalPort()); p("no"); } catch (BindException e) { p("in use: " + e.getMessage().startsWith("Address already in use")); }
        t2.close();
        p(new Socket());
        p(new ServerSocket().isBound());

        /* UDP */
        DatagramSocket a = new DatagramSocket(0), b = new DatagramSocket(0);
        byte[] msg = "ping".getBytes();
        a.send(new DatagramPacket(msg, msg.length, lo, b.getLocalPort()));
        DatagramPacket rp = new DatagramPacket(new byte[100], 100);
        b.setSoTimeout(2000);
        b.receive(rp);
        p(new String(rp.getData(), 0, rp.getLength()) + " " + rp.getLength() + " " + rp.getAddress() + " " + (rp.getPort() == a.getLocalPort()));
        byte[] back = "pong!".getBytes();
        b.send(new DatagramPacket(back, back.length, rp.getSocketAddress()));
        DatagramPacket rp2 = new DatagramPacket(new byte[3], 3);
        a.setSoTimeout(2000);
        a.receive(rp2);
        p(rp2.getLength() + " " + new String(rp2.getData(), 0, 3));
        a.setSoTimeout(50);
        try { a.receive(rp2); } catch (SocketTimeoutException e) { p(e.getMessage()); }
        a.close(); b.close();
        p(a.isClosed());
        DatagramPacket dp = new DatagramPacket(new byte[10], 2, 5);
        p(dp.getOffset() + " " + dp.getLength() + " " + dp.getAddress());
    }
}
