package java.util.regex;

public final class Matcher implements MatchResult {
    Pattern pat;
    CharSequence text;
    int from, to;
    int[] gs, ge, tmp, cnt, lastpos;
    int matchEnd, target = -1, atomEnd;
    boolean requireEnd;
    private int first = -1, last = 0;          // bounds of the last match (first -1: none)
    private int appendPos;

    Matcher(Pattern p, CharSequence t) {
        pat = p; text = t;
        reset();
    }
    public Pattern pattern() { return pat; }
    public Matcher reset() {
        from = 0; to = text.length();
        int n = pat.groups + 1;
        gs = new int[n]; ge = new int[n]; tmp = new int[n];
        cnt = new int[pat.loops + 1]; lastpos = new int[pat.loops + 1];
        first = -1; last = 0; appendPos = 0; nextFrom = 0;
        clear();
        return this;
    }
    public Matcher reset(CharSequence in) { text = in; return reset(); }
    public Matcher usePattern(Pattern p) { pat = p; int a = appendPos; reset(); appendPos = a; return this; }
    public Matcher region(int start, int end) {
        if (start < 0 || end > text.length() || start > end) throw new IndexOutOfBoundsException("start");
        reset(); from = start; to = end; nextFrom = start;
        return this;
    }
    public int regionStart() { return from; }
    public int regionEnd() { return to; }
    private void clear() { for (int i = 0; i < gs.length; i++) { gs[i] = -1; ge[i] = -1; tmp[i] = -1; } }

    private boolean run(int at, boolean full) {
        clear();
        for (int i = 0; i < cnt.length; i++) { cnt[i] = 0; lastpos[i] = -1; }
        requireEnd = full;
        target = -1;
        if (!pat.start.match(this, at)) return false;
        first = at; last = matchEnd;
        gs[0] = at; ge[0] = matchEnd;
        return true;
    }
    private int nextFrom;
    private boolean ok(boolean r) {
        if (r) nextFrom = last == first ? last + 1 : last; else { first = -1; nextFrom = to + 1; }
        return r;
    }
    public boolean matches() { return ok(run(from, true)); }
    public boolean lookingAt() { return ok(run(from, false)); }
    public boolean find() {
        for (int i = nextFrom; i <= to; i++) if (run(i, false)) return ok(true);
        return ok(false);
    }
    public boolean find(int start) {
        if (start < 0 || start > text.length()) throw new IndexOutOfBoundsException("Illegal start index");
        reset();
        nextFrom = start;
        return find();
    }
    public boolean hitEnd() { return last == to; }

    private void need() { if (first < 0) throw new IllegalStateException("No match found"); }
    public int start() { need(); return first; }
    public int end() { need(); return last; }
    public int start(int g) { need(); if (g < 0 || g > pat.groups) throw new IndexOutOfBoundsException("No group " + g); return gs[g]; }
    public int end(int g) { need(); if (g < 0 || g > pat.groups) throw new IndexOutOfBoundsException("No group " + g); return ge[g]; }
    public int start(String name) { return start(index(name)); }
    public int end(String name) { return end(index(name)); }
    public String group() { return group(0); }
    public String group(int g) {
        need();
        if (g < 0 || g > pat.groups) throw new IndexOutOfBoundsException("No group " + g);
        if (gs[g] < 0) return null;
        return text.subSequence(gs[g], ge[g]).toString();
    }
    private int index(String name) {
        Object g = pat.names.get(name);
        if (g == null) throw new IllegalArgumentException("No group with name <" + name + ">");
        return ((Integer) g).intValue();
    }
    public String group(String name) { return group(index(name)); }
    public int groupCount() { return pat.groups; }
    public MatchResult toMatchResult() {
        need();
        final int[] s = new int[gs.length], e = new int[gs.length];
        System.arraycopy(gs, 0, s, 0, s.length); System.arraycopy(ge, 0, e, 0, e.length);
        final String t = text.toString();
        return new MatchResult() {
            public int start() { return s[0]; }
            public int start(int g) { return s[g]; }
            public int end() { return e[0]; }
            public int end(int g) { return e[g]; }
            public String group() { return group(0); }
            public String group(int g) { return s[g] < 0 ? null : t.substring(s[g], e[g]); }
            public int groupCount() { return s.length - 1; }
        };
    }

    public static String quoteReplacement(String s) {
        if (s.indexOf('\\') < 0 && s.indexOf('$') < 0) return s;
        StringBuffer sb = new StringBuffer();
        for (int i = 0; i < s.length(); i++) { char c = s.charAt(i); if (c == '\\' || c == '$') sb.append('\\'); sb.append(c); }
        return sb.toString();
    }
    public Matcher appendReplacement(StringBuffer sb, String repl) {
        need();
        sb.append(text.subSequence(appendPos, first).toString());
        int n = repl.length();
        for (int i = 0; i < n; i++) {
            char c = repl.charAt(i);
            if (c == '\\') {
                i++;
                if (i >= n) throw new IllegalArgumentException("character to be escaped is missing");
                sb.append(repl.charAt(i));
            } else if (c == '$') {
                i++;
                if (i >= n) throw new IllegalArgumentException("Illegal group reference: group index is missing");
                int g;
                if (repl.charAt(i) == '{') {
                    int e = repl.indexOf('}', i);
                    if (e < 0) throw new IllegalArgumentException("named capturing group is missing trailing '}'");
                    g = index(repl.substring(i + 1, e));
                    i = e;
                } else {
                    int d = repl.charAt(i) - '0';
                    if (d < 0 || d > 9) throw new IllegalArgumentException("Illegal group reference");
                    g = d;
                    while (i + 1 < n && repl.charAt(i + 1) >= '0' && repl.charAt(i + 1) <= '9' && g * 10 + (repl.charAt(i + 1) - '0') <= pat.groups) { g = g * 10 + (repl.charAt(i + 1) - '0'); i++; }
                    if (g > pat.groups) throw new IndexOutOfBoundsException("No group " + g);
                }
                String s = group(g);
                if (s != null) sb.append(s);
            } else sb.append(c);
        }
        appendPos = last;
        return this;
    }
    public StringBuffer appendTail(StringBuffer sb) { sb.append(text.subSequence(appendPos, text.length()).toString()); return sb; }
    public String replaceAll(String repl) {
        reset();
        StringBuffer sb = new StringBuffer();
        boolean any = false;
        while (find()) { appendReplacement(sb, repl); any = true; }
        if (!any) return text.toString();
        return appendTail(sb).toString();
    }
    public String replaceFirst(String repl) {
        reset();
        if (!find()) return text.toString();
        StringBuffer sb = new StringBuffer();
        appendReplacement(sb, repl);
        return appendTail(sb).toString();
    }
    public String toString() { return "java.util.regex.Matcher[pattern=" + pat + " region=" + from + "," + to + " lastmatch=" + (first >= 0 ? group() : "") + "]"; }
}
