import java.net.*;
import java.util.*;

public class T19Uri {
    static void p(Object o) { System.out.println(o); }
    static void uri(String s) {
        try {
            URI u = new URI(s);
            p(s + " -> scheme=" + u.getScheme() + " ssp=" + u.getSchemeSpecificPart() + " auth=" + u.getAuthority() + " user=" + u.getUserInfo() + " host=" + u.getHost() + " port=" + u.getPort()
                + " path=" + u.getPath() + " query=" + u.getQuery() + " frag=" + u.getFragment() + " abs=" + u.isAbsolute() + " opaque=" + u.isOpaque());
        } catch (URISyntaxException e) { p(s + " -> " + e.getMessage()); }
    }
    public static void main(String[] a) throws Exception {
        String[] t = { "http://user:pw@Example.com:8080/a/b%20c/d.html?x=1&y=%41#top", "http://example.com", "http://example.com/", "mailto:joe@example.com", "file:///tmp/x.txt",
            "/just/a/path", "rel/path?q", "?only=query", "#frag", "urn:isbn:0451450523", "http://[::1]:80/x", "ftp://ftp.example.org/pub/", "a b", "http://example.com/a b", "http://host/%zz",
            "http:", ":nope", "1http://x", "http://host:port/", "//host/path", "x:y:z", "" };
        for (int i = 0; i < t.length; i++) uri(t[i]);
        URI base = new URI("http://a/b/c/d;p?q");
        String[] rel = { "g:h", "g", "./g", "g/", "/g", "//g", "?y", "g?y", "#s", "g#s", "g?y#s", ";x", "g;x", "", ".", "./", "..", "../", "../g", "../..", "../../", "../../g", "../../../g", "g.", ".g", "g..", "..g", "./../g", "./g/.", "g/./h", "g/../h" };
        for (int i = 0; i < rel.length; i++) p("[" + rel[i] + "] " + base.resolve(rel[i]));
        p(new URI("http://a/b/../c/./d").normalize() + " " + new URI("../../x/y").normalize() + " " + new URI("a/b/../../..").normalize() + " " + new URI("/a/../../b").normalize());
        p(new URI("http://a/b/").relativize(new URI("http://a/b/c/d")) + " " + new URI("http://a/b").relativize(new URI("http://a/b/c")) + " " + new URI("http://a/b/").relativize(new URI("http://x/b/c")));
        p(new URI("http", "host", "/a b/ü", "frag") + " " + new URI("http", "u", "h", 81, "/p", "q=1 2", null) + " " + new URI("mailto", "a@b.c", null));
        p(new URI("HTTP://EXAMPLE.com/a").equals(new URI("http://example.com/a")) + " " + new URI("http://a/b").equals(new URI("http://a/B")) + " " + (new URI("http://a/x").compareTo(new URI("http://a/y")) < 0));
        p(URI.create("http://a/b?c").toURL() + " " + URI.create("a%20b").getPath() + " " + URI.create("a%20b").getRawPath() + " " + URI.create("http://a/ü").toASCIIString());
        try { URI.create("a b"); } catch (IllegalArgumentException e) { p("IAE " + e.getMessage()); }

        URL u = new URL("http://user@Example.com:8080/dir/file.txt?a=b&c=d#ref");
        p(u.getProtocol() + " " + u.getHost() + " " + u.getPort() + " " + u.getDefaultPort() + " " + u.getFile() + " " + u.getPath() + " " + u.getQuery() + " " + u.getRef() + " " + u.getAuthority() + " " + u.getUserInfo());
        p(u + " | " + new URL("http://h").getFile().length() + " " + new URL("http://h/").getPath() + " " + new URL("file:/tmp/a b").getPath() + " " + new URL("file:///tmp/x") + " " + new URL("HTTP://h/x").getProtocol());
        URL ctx = new URL("http://h/a/b/c.html?q#r");
        String[] us = { "d.html", "../d.html", "/x/y", "//other/z", "?n=1", "#f", "e/f/../g", "http://abs/p", "./h", "../../../up" };
        for (int i = 0; i < us.length; i++) p("[" + us[i] + "] " + new URL(ctx, us[i]));
        try { new URL("nope://x"); } catch (MalformedURLException e) { p(e.getMessage()); }
        try { new URL("noprotocol"); } catch (MalformedURLException e) { p(e.getMessage()); }
        p(new URL("http", "h", 90, "/f").toString() + " " + new URL("http", "h", "/f") + " " + new URL("http://h:80/x").equals(new URL("http://h/x")) + " " + new URL("http://h/x").toURI());

        p(URLEncoder.encode("a b&c=d/é€~*-._", "UTF-8") + " " + URLEncoder.encode("ü", "ISO-8859-1") + " " + URLEncoder.encode("😀x", "UTF-8"));
        p(URLDecoder.decode("a+b%26c%3Dd%2F%C3%A9%E2%82%AC", "UTF-8") + " " + URLDecoder.decode("%FC", "ISO-8859-1") + " " + URLDecoder.decode("plain", "UTF-8").length());
        try { URLDecoder.decode("%zz", "UTF-8"); } catch (IllegalArgumentException e) { p(e.getMessage()); }
        try { URLDecoder.decode("abc%2", "UTF-8"); } catch (IllegalArgumentException e) { p(e.getMessage()); }
        try { URLDecoder.decode("abc%", "UTF-8"); } catch (IllegalArgumentException e) { p(e.getMessage()); }
        String all = "key=välue &x=1/2?#";
        p(URLDecoder.decode(URLEncoder.encode(all, "UTF-8"), "UTF-8").equals(all));
    }
}
