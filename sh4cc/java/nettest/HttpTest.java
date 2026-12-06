import java.io.*;
import java.net.*;
import java.util.*;

public class HttpTest {
    static void p(Object o) { System.out.println(o); }
    static String slurp(InputStream in) throws IOException {
        StringBuffer sb = new StringBuffer();
        byte[] b = new byte[1000];
        int n;
        while ((n = in.read(b)) > 0) sb.append(new String(b, 0, n, "ISO-8859-1"));
        return sb.toString();
    }
    public static void main(String[] args) throws Exception {
        String base = "http://127.0.0.1:" + args[0];
        HttpURLConnection c = (HttpURLConnection) new URL(base + "/hello").openConnection();
        p(c.getResponseCode() + " " + c.getResponseMessage() + " " + c.getContentType() + " " + c.getContentLength() + " " + c.getHeaderField("x-test") + " " + c.getRequestMethod());
        p(slurp(c.getInputStream()).trim());
        p(c.getHeaderField("Set-Cookie") + " " + (c.getHeaderFieldKey(1) != null) + " " + (c.getHeaderField(0).startsWith("HTTP/1.")));
        p(slurp(new URL(base + "/hello").openStream()).length());
        String big = slurp(new URL(base + "/big").openStream());
        boolean ok = big.length() == 100000;
        for (int i = 0; ok && i < big.length(); i++) if (big.charAt(i) != (char) ((i * 7 + (i >> 8)) & 255)) ok = false;
        p("big " + ok);
        String ch = slurp(new URL(base + "/chunked").openStream());
        p("chunked " + ch.length() + " " + ch.substring(0, 12));
        p(slurp(new URL(base + "/eof").openStream()));
        p(slurp(new URL(base + "/redir").openStream()).trim());
        p(slurp(new URL(base + "/redir2").openStream()).trim());
        HttpURLConnection nr = (HttpURLConnection) new URL(base + "/redir").openConnection();
        nr.setInstanceFollowRedirects(false);
        p(nr.getResponseCode() + " " + nr.getHeaderField("Location"));
        p(slurp(new URL(base + "/q?a=b&c=d%20e").openStream()));
        try { new URL(base + "/missing").openStream(); p("no"); } catch (FileNotFoundException e) { p("FNF " + e.getMessage().endsWith("/missing")); }
        HttpURLConnection e5 = (HttpURLConnection) new URL(base + "/err500").openConnection();
        try { e5.getInputStream(); p("no"); } catch (IOException e) { p(e.getMessage().startsWith("Server returned HTTP response code: 500")); }
        p(e5.getResponseCode() + " " + slurp(e5.getErrorStream()).trim());
        HttpURLConnection h = (HttpURLConnection) new URL(base + "/hello").openConnection();
        h.setRequestMethod("HEAD");
        p(h.getResponseCode() + " " + h.getContentLength() + " " + slurp(h.getInputStream()).length());
        HttpURLConnection post = (HttpURLConnection) new URL(base + "/echo").openConnection();
        post.setDoOutput(true);
        post.setRequestProperty("Content-Type", "text/x-test");
        OutputStream o = post.getOutputStream();
        o.write("send this back".getBytes());
        o.close();
        p(post.getRequestMethod() + " " + post.getResponseCode() + " " + post.getHeaderField("X-Type") + " " + post.getHeaderField("X-Len") + " " + slurp(post.getInputStream()));
        try { new URL("http://127.0.0.1:1/").openStream(); p("no"); } catch (ConnectException e) { p("refused"); }
        URLConnection fc = new File("T.tmp").toURI().toURL().openConnection();
        FileOutputStream fo = new FileOutputStream("T.tmp"); fo.write("file body".getBytes()); fo.close();
        p(slurp(fc.getInputStream()) + " " + fc.getContentLength());
        new File("T.tmp").delete();
        try { new URL("https://127.0.0.1/").openStream(); } catch (IOException e) { p("https refused"); }
    }
}
