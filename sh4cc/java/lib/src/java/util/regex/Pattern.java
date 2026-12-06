package java.util.regex;

import java.util.ArrayList;
import java.util.HashMap;

/** A backtracking regular expression engine (java.util.regex syntax: classes, groups, lookaround, backrefs, lazy/possessive quantifiers, flags). */
public final class Pattern implements java.io.Serializable {
    public static final int UNIX_LINES = 1, CASE_INSENSITIVE = 2, COMMENTS = 4, MULTILINE = 8, LITERAL = 16, DOTALL = 32,
        UNICODE_CASE = 64, CANON_EQ = 128, UNICODE_CHARACTER_CLASS = 256;

    final String pattern;
    final int flags;
    Node start;                 // first node of the program
    int groups;                 // number of capturing groups
    int loops;                  // number of loop counters
    HashMap names = new HashMap();
    private int pos;
    private int cflags;

    private Pattern(String p, int f) {
        pattern = p; flags = f; cflags = f;
        if ((f & LITERAL) != 0) {
            Node first = null, last = null;
            for (int i = 0; i < p.length(); i++) {
                Node n = new Ch(p.charAt(i), (f & CASE_INSENSITIVE) != 0);
                if (first == null) first = n; else last.next = n;
                last = n;
            }
            Node acc = new Accept();
            if (first == null) start = acc; else { last.next = acc; start = first; }
            return;
        }
        Node[] pair = parseAlt();
        if (pos < p.length()) throw err(p.charAt(pos) == ')' ? "Unmatched closing ')'" : "Unexpected character", pos - 1 < 0 ? 0 : pos - 1);
        Node acc = new Accept();
        pair[1].next = acc;
        start = pair[0];
    }

    public static Pattern compile(String regex) { return new Pattern(regex, 0); }
    public static Pattern compile(String regex, int flags) { return new Pattern(regex, flags); }
    public String pattern() { return pattern; }
    public String toString() { return pattern; }
    public int flags() { return flags; }
    public Matcher matcher(CharSequence in) { return new Matcher(this, in); }
    public static boolean matches(String regex, CharSequence in) { return compile(regex).matcher(in).matches(); }
    public static String quote(String s) {
        if (s.indexOf("\\E") < 0) return "\\Q" + s + "\\E";
        StringBuffer sb = new StringBuffer("\\Q");
        int cur = 0, i;
        while ((i = s.indexOf("\\E", cur)) >= 0) { sb.append(s.substring(cur, i)); cur = i + 2; sb.append("\\E\\\\E\\Q"); }
        return sb.append(s.substring(cur)).append("\\E").toString();
    }
    public String[] split(CharSequence input) { return split(input, 0); }
    public String[] split(CharSequence input, int limit) {
        int index = 0;
        boolean limited = limit > 0;
        ArrayList list = new ArrayList();
        Matcher m = matcher(input);
        String s = input.toString();
        while (m.find()) {
            if (!limited || list.size() < limit - 1) {
                if (index == 0 && index == m.start() && m.start() == m.end()) continue;
                list.add(s.substring(index, m.start()));
                index = m.end();
            } else if (list.size() == limit - 1) {
                list.add(s.substring(index));
                index = m.end();
            }
        }
        if (index == 0) return new String[] { s };
        if (!limited || list.size() < limit) list.add(s.substring(index));
        int n = list.size();
        if (limit == 0) while (n > 0 && ((String) list.get(n - 1)).length() == 0) n--;
        String[] r = new String[n];
        for (int i = 0; i < n; i++) r[i] = (String) list.get(i);
        return r;
    }

    // entry points used by String.replaceAll & co (the VM calls these)
    static boolean matches0(String regex, String in) { return compile(regex).matcher(in).matches(); }
    static String replaceAll0(String regex, String in, String repl) { return compile(regex).matcher(in).replaceAll(repl); }
    static String replaceFirst0(String regex, String in, String repl) { return compile(regex).matcher(in).replaceFirst(repl); }
    static String[] split0(String regex, String in, int limit) { return compile(regex).split(in, limit); }

    // ================================================================== matching nodes
    static abstract class Node {
        Node next;
        abstract boolean match(Matcher m, int i);
    }
    static final class Accept extends Node {
        boolean match(Matcher m, int i) {
            if (m.requireEnd && i != m.to) return false;
            m.matchEnd = i;
            return true;
        }
    }
    static final class Join extends Node { boolean match(Matcher m, int i) { return next.match(m, i); } }
    static boolean eq(int a, int b, boolean ci) {
        if (a == b) return true;
        if (!ci) return false;
        return Character.toLowerCase((char) a) == Character.toLowerCase((char) b) || Character.toUpperCase((char) a) == Character.toUpperCase((char) b);
    }
    static abstract class One extends Node {            // consumes exactly one char
        abstract boolean is(Matcher m, int c);
        boolean match(Matcher m, int i) { return i < m.to && is(m, m.text.charAt(i)) && next.match(m, i + 1); }
    }
    static final class Ch extends One {
        final char c; final boolean ci;
        Ch(char c, boolean ci) { this.c = c; this.ci = ci; }
        boolean is(Matcher m, int x) { return eq(c, x, ci); }
    }
    static final class Any extends One {
        final boolean dotall, unix;
        Any(boolean d, boolean u) { dotall = d; unix = u; }
        boolean is(Matcher m, int c) { return dotall || (c != '\n' && (unix || (c != '\r' && c != 0x85 && c != 0x2028 && c != 0x2029))); }
    }
    static final class SetN extends One {
        final CSet set;
        SetN(CSet s) { set = s; }
        boolean is(Matcher m, int c) { return set.has(c); }
    }
    static final class Bol extends Node {
        final boolean multi;
        Bol(boolean m) { multi = m; }
        boolean match(Matcher m, int i) {
            if (i == m.from || (multi && i > m.from && i < m.to && m.text.charAt(i - 1) == '\n')) return next.match(m, i);
            return false;
        }
    }
    static final class Eol extends Node {
        final boolean multi;
        Eol(boolean m) { multi = m; }
        boolean match(Matcher m, int i) {
            boolean ok;
            if (i == m.to) ok = true;
            else if (multi) ok = m.text.charAt(i) == '\n' || (m.text.charAt(i) == '\r' && i + 1 < m.to && m.text.charAt(i + 1) == '\n');
            else ok = (i == m.to - 1 && m.text.charAt(i) == '\n') || (i == m.to - 2 && m.text.charAt(i) == '\r' && m.text.charAt(i + 1) == '\n');
            return ok && next.match(m, i);
        }
    }
    static final class Edge extends Node {             // \A \z \Z
        final int kind;
        Edge(int k) { kind = k; }
        boolean match(Matcher m, int i) {
            boolean ok;
            if (kind == 0) ok = i == m.from;
            else if (kind == 1) ok = i == m.to;
            else ok = i == m.to || (i == m.to - 1 && m.text.charAt(i) == '\n');
            return ok && next.match(m, i);
        }
    }
    static boolean word(Matcher m, int i) {
        if (i < m.from || i >= m.to) return false;
        char c = m.text.charAt(i);
        return Character.isLetterOrDigit(c) || c == '_';
    }
    static final class WordB extends Node {
        final boolean neg;
        WordB(boolean n) { neg = n; }
        boolean match(Matcher m, int i) {
            boolean b = word(m, i - 1) != word(m, i);
            return b != neg && next.match(m, i);
        }
    }
    static final class GStart extends Node {
        final int n;
        GStart(int n) { this.n = n; }
        boolean match(Matcher m, int i) {
            int old = m.tmp[n];
            m.tmp[n] = i;
            if (next.match(m, i)) return true;
            m.tmp[n] = old;
            return false;
        }
    }
    static final class GEnd extends Node {
        final int n;
        GEnd(int n) { this.n = n; }
        boolean match(Matcher m, int i) {
            int os = m.gs[n], oe = m.ge[n];
            m.gs[n] = m.tmp[n]; m.ge[n] = i;
            if (next.match(m, i)) return true;
            m.gs[n] = os; m.ge[n] = oe;
            return false;
        }
    }
    static final class Branch extends Node {
        final Node[] alts;
        Branch(Node[] a) { alts = a; }
        boolean match(Matcher m, int i) {
            for (int k = 0; k < alts.length; k++) if (alts[k].match(m, i)) return true;
            return false;
        }
    }
    static final class Backref extends Node {
        final int n; final boolean ci;
        Backref(int n, boolean ci) { this.n = n; this.ci = ci; }
        boolean match(Matcher m, int i) {
            if (n >= m.gs.length || m.gs[n] < 0) return false;
            int len = m.ge[n] - m.gs[n];
            if (i + len > m.to) return false;
            for (int k = 0; k < len; k++) if (!eq(m.text.charAt(m.gs[n] + k), m.text.charAt(i + k), ci)) return false;
            return next.match(m, i + len);
        }
    }
    static final class Look extends Node {              // lookahead / lookbehind
        Node body; final boolean neg, behind;
        Look(boolean neg, boolean behind) { this.neg = neg; this.behind = behind; }
        boolean match(Matcher m, int i) {
            boolean r = false;
            int oldTarget = m.target;
            int[] sg = null;
            if (neg) { sg = new int[m.gs.length * 2]; System.arraycopy(m.gs, 0, sg, 0, m.gs.length); System.arraycopy(m.ge, 0, sg, m.gs.length, m.gs.length); }
            if (behind) {
                m.target = i;
                for (int j = i; j >= m.from && !r; j--) r = body.match(m, j);
            } else {
                m.target = -1;
                r = body.match(m, i);
            }
            m.target = oldTarget;
            if (neg) {
                System.arraycopy(sg, 0, m.gs, 0, m.gs.length); System.arraycopy(sg, m.gs.length, m.ge, 0, m.gs.length);
                return !r && next.match(m, i);
            }
            return r && next.match(m, i);
        }
    }
    static final class LookEnd extends Node {
        boolean match(Matcher m, int i) { return m.target < 0 || i == m.target; }
    }
    static final class Atomic extends Node {
        Node body;
        boolean match(Matcher m, int i) {
            int saved = m.atomEnd;
            if (!body.match(m, i)) return false;
            int e = m.atomEnd;
            m.atomEnd = saved;
            return next.match(m, e);
        }
    }
    static final class AtomicEnd extends Node {
        boolean match(Matcher m, int i) { m.atomEnd = i; return true; }
    }
    // greedy / lazy / possessive repetition of a single-char node (fast path, iterative)
    static final class Simple extends Node {
        final One one; final int min, max, type;       // type 0 greedy 1 lazy 2 possessive
        Simple(One o, int min, int max, int type) { one = o; this.min = min; this.max = max; this.type = type; }
        boolean match(Matcher m, int i) {
            int n = 0;
            int limit = max < 0 ? Integer.MAX_VALUE : max;
            if (type == 1) {
                while (n < min) { if (i + n >= m.to || !one.is(m, m.text.charAt(i + n))) return false; n++; }
                for (;;) {
                    if (next.match(m, i + n)) return true;
                    if (n >= limit || i + n >= m.to || !one.is(m, m.text.charAt(i + n))) return false;
                    n++;
                }
            }
            while (n < limit && i + n < m.to && one.is(m, m.text.charAt(i + n))) n++;
            if (n < min) return false;
            if (type == 2) return next.match(m, i + n);
            for (; n >= min; n--) if (next.match(m, i + n)) return true;
            return false;
        }
    }
    static final class Loop extends Node {              // general repetition
        Node body; final int min, max, type, id;
        Loop(int min, int max, int type, int id) { this.min = min; this.max = max; this.type = type; this.id = id; }
        boolean match(Matcher m, int i) {
            int c0 = m.cnt[id], p0 = m.lastpos[id];
            m.cnt[id] = 0; m.lastpos[id] = -1;
            if (iter(m, i)) return true;
            m.cnt[id] = c0; m.lastpos[id] = p0;
            return false;
        }
        boolean iter(Matcher m, int i) {
            int c = m.cnt[id];
            if (c < min) {
                m.cnt[id] = c + 1;
                int lp = m.lastpos[id]; m.lastpos[id] = i;
                if (body.match(m, i)) return true;
                m.cnt[id] = c; m.lastpos[id] = lp;
                return false;
            }
            boolean can = (max < 0 || c < max) && i != m.lastpos[id];
            if (type == 1) {
                if (next.match(m, i)) return true;
                if (!can) return false;
                m.cnt[id] = c + 1;
                int lp = m.lastpos[id]; m.lastpos[id] = i;
                if (body.match(m, i)) return true;
                m.cnt[id] = c; m.lastpos[id] = lp;
                return false;
            }
            if (can) {
                m.cnt[id] = c + 1;
                int lp = m.lastpos[id]; m.lastpos[id] = i;
                if (body.match(m, i)) return true;
                m.cnt[id] = c; m.lastpos[id] = lp;
            }
            return next.match(m, i);
        }
    }
    static final class LoopTail extends Node {
        final Loop loop;
        LoopTail(Loop l) { loop = l; }
        boolean match(Matcher m, int i) { return loop.iter(m, i); }
    }

    // ================================================================== character sets
    static abstract class CSet {
        abstract boolean has(int c);
    }
    static final class Ranges extends CSet {
        int[] lo = new int[8], hi = new int[8]; int n; final boolean ci;
        Ranges(boolean ci) { this.ci = ci; }
        void add(int a, int b) {
            if (n == lo.length) { int[] l = new int[n * 2], h = new int[n * 2]; System.arraycopy(lo, 0, l, 0, n); System.arraycopy(hi, 0, h, 0, n); lo = l; hi = h; }
            lo[n] = a; hi[n] = b; n++;
        }
        boolean raw(int c) { for (int i = 0; i < n; i++) if (c >= lo[i] && c <= hi[i]) return true; return false; }
        boolean has(int c) {
            if (raw(c)) return true;
            if (ci) { int l = Character.toLowerCase((char) c), u = Character.toUpperCase((char) c); return (l != c && raw(l)) || (u != c && raw(u)); }
            return false;
        }
    }
    static final class Union extends CSet {
        final ArrayList parts = new ArrayList();
        boolean has(int c) { for (int i = 0; i < parts.size(); i++) if (((CSet) parts.get(i)).has(c)) return true; return false; }
    }
    static final class Not extends CSet {
        final CSet s;
        Not(CSet s) { this.s = s; }
        boolean has(int c) { return !s.has(c); }
    }
    static final class Both extends CSet {
        final CSet a, b;
        Both(CSet a, CSet b) { this.a = a; this.b = b; }
        boolean has(int c) { return a.has(c) && b.has(c); }
    }
    static final class Named extends CSet {                 // \d \w \s and \p{...}
        final String name;
        Named(String n) { name = n; }
        boolean has(int c) {
            char ch = (char) c;
            if (name.equals("d") || name.equals("Digit")) return c >= '0' && c <= '9';
            if (name.equals("w")) return (c >= '0' && c <= '9') || (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || c == '_';
            if (name.equals("s") || name.equals("Space")) return c == ' ' || (c >= 9 && c <= 13);
            if (name.equals("h")) return c == ' ' || c == '\t' || c == 0xA0;
            if (name.equals("v")) return c == '\n' || c == 0x0B || c == '\f' || c == '\r' || c == 0x85 || c == 0x2028 || c == 0x2029;
            if (name.equals("Lower") || name.equals("Ll") || name.equals("javaLowerCase") || name.equals("IsLowercase")) return Character.isLowerCase(ch);
            if (name.equals("Upper") || name.equals("Lu") || name.equals("javaUpperCase") || name.equals("IsUppercase")) return Character.isUpperCase(ch);
            if (name.equals("Alpha") || name.equals("L") || name.equals("IsAlphabetic") || name.equals("IsLetter") || name.equals("javaLetter")) return name.equals("Alpha") ? (c < 128 && Character.isLetter(ch)) : Character.isLetter(ch);
            if (name.equals("Alnum")) return c < 128 && Character.isLetterOrDigit(ch);
            if (name.equals("Nd") || name.equals("N") || name.equals("IsDigit") || name.equals("javaDigit")) return Character.isDigit(ch);
            if (name.equals("ASCII")) return c < 128;
            if (name.equals("Punct") || name.equals("P")) return (c >= 33 && c <= 47) || (c >= 58 && c <= 64) || (c >= 91 && c <= 96) || (c >= 123 && c <= 126);
            if (name.equals("Blank")) return c == ' ' || c == '\t';
            if (name.equals("Cntrl")) return c < 32 || c == 127;
            if (name.equals("Graph")) return c > 32 && c < 127;
            if (name.equals("Print")) return c >= 32 && c < 127;
            if (name.equals("XDigit")) return (c >= '0' && c <= '9') || (c >= 'a' && c <= 'f') || (c >= 'A' && c <= 'F');
            if (name.equals("javaWhitespace") || name.equals("IsWhite_Space")) return Character.isWhitespace(ch);
            if (name.equals("Z") || name.equals("Zs")) return Character.isSpaceChar(ch);
            return false;
        }
    }

    // ================================================================== parser
    private PatternSyntaxException err(String m, int at) { return new PatternSyntaxException(m, pattern, at); }
    private boolean more() { return pos < pattern.length(); }
    private char peek() { return pattern.charAt(pos); }
    private boolean flag(int f) { return (cflags & f) != 0; }

    private void skipComments() {
        if (!flag(COMMENTS)) return;
        while (more()) {
            char c = peek();
            if (c == ' ' || c == '\t' || c == '\n' || c == '\r' || c == '\f') pos++;
            else if (c == '#') { while (more() && peek() != '\n') pos++; }
            else break;
        }
    }

    /** returns {first, last}; the last node's next is left open */
    private Node[] parseAlt() {
        ArrayList alts = new ArrayList();
        Node join = new Join();
        for (;;) {
            Node[] seq = parseSeq();
            seq[1].next = join;
            alts.add(seq[0]);
            if (more() && peek() == '|') { pos++; continue; }
            break;
        }
        if (alts.size() == 1) return new Node[] { (Node) alts.get(0), join };
        Node[] a = new Node[alts.size()];
        for (int i = 0; i < a.length; i++) a[i] = (Node) alts.get(i);
        return new Node[] { new Branch(a), join };
    }
    private Node[] parseSeq() {
        Node head = new Join(), tail = head;
        for (;;) {
            skipComments();
            if (!more() || peek() == '|' || peek() == ')') break;
            Node[] atom = parseAtom();
            if (atom == null) continue;
            atom = parseQuant(atom);
            tail.next = atom[0];
            tail = atom[1];
        }
        return new Node[] { head, tail };
    }
    private Node[] one(Node n) { return new Node[] { n, n }; }

    private Node[] parseQuant(Node[] atom) {
        skipComments();
        if (!more()) return atom;
        char c = peek();
        int min, max;
        if (c == '*') { min = 0; max = -1; pos++; }
        else if (c == '+') { min = 1; max = -1; pos++; }
        else if (c == '?') { min = 0; max = 1; pos++; }
        else if (c == '{') {
            int save = pos;
            pos++;
            int a = -1, b;
            int st = pos;
            while (more() && peek() >= '0' && peek() <= '9') pos++;
            if (pos == st) { pos = save; throw err("Illegal repetition", save); }
            a = Integer.parseInt(pattern.substring(st, pos));
            b = a;
            if (more() && peek() == ',') {
                pos++;
                st = pos;
                while (more() && peek() >= '0' && peek() <= '9') pos++;
                b = pos == st ? -1 : Integer.parseInt(pattern.substring(st, pos));
            }
            if (!more() || peek() != '}') throw err("Unclosed counted closure", pos);
            pos++;
            if (b >= 0 && b < a) throw err("Illegal repetition range", save);
            min = a; max = b;
        } else return atom;
        int type = 0;
        if (more() && peek() == '?') { type = 1; pos++; }
        else if (more() && peek() == '+') { type = 2; pos++; }
        if (atom[0] == atom[1] && atom[0] instanceof One) return one(new Simple((One) atom[0], min, max, type));
        if (min == 1 && max == 1) return atom;
        if (type == 2) {                                       // possessive: atomic group around a greedy loop
            Loop lp = new Loop(min, max, 0, loops++);
            LoopTail t = new LoopTail(lp);
            lp.body = atom[0]; atom[1].next = t;
            Atomic a = new Atomic();
            AtomicEnd e = new AtomicEnd();
            lp.next = e;
            a.body = lp;
            return one(a);
        }
        Loop lp = new Loop(min, max, type, loops++);
        LoopTail t = new LoopTail(lp);
        lp.body = atom[0]; atom[1].next = t;
        Node exit = new Join();
        lp.next = exit;
        return new Node[] { lp, exit };
    }

    private int hex(int n) {
        if (pos + n > pattern.length()) throw err("Illegal hexadecimal escape sequence", pos);
        int v = 0;
        for (int i = 0; i < n; i++) {
            int d = Character.digit(pattern.charAt(pos++), 16);
            if (d < 0) throw err("Illegal hexadecimal escape sequence", pos - 1);
            v = v * 16 + d;
        }
        return v;
    }
    /** an escape that stands for one literal char, after the backslash; -1 if it is not one */
    private int literalEscape(char c) {
        switch (c) {
        case 't': return '\t'; case 'n': return '\n'; case 'r': return '\r'; case 'f': return '\f'; case 'a': return 7; case 'e': return 27;
        case '0': {
            int v = 0, k = 0;
            while (k < 3 && more() && peek() >= '0' && peek() <= '7' && v * 8 + (peek() - '0') < 256) { v = v * 8 + (peek() - '0'); pos++; k++; }
            if (k == 0) throw err("Illegal octal escape sequence", pos);
            return v;
        }
        case 'x': return hex(2);
        case 'u': return hex(4);
        case 'c': return pattern.charAt(pos++) ^ 64;
        }
        return -1;
    }
    private CSet named(char c) {
        switch (c) {
        case 'd': return new Named("d");
        case 'D': return new Not(new Named("d"));
        case 'w': return new Named("w");
        case 'W': return new Not(new Named("w"));
        case 's': return new Named("s");
        case 'S': return new Not(new Named("s"));
        case 'h': return new Named("h");
        case 'H': return new Not(new Named("h"));
        case 'v': return new Named("v");
        case 'V': return new Not(new Named("v"));
        }
        return null;
    }
    private CSet property(boolean neg) {
        String name;
        if (!more()) throw err("Illegal/unsupported escape sequence", pos);
        if (peek() == '{') {
            int e = pattern.indexOf('}', pos);
            if (e < 0) throw err("Unclosed character family", pos);
            name = pattern.substring(pos + 1, e);
            pos = e + 1;
        } else name = String.valueOf(pattern.charAt(pos++));
        if (name.startsWith("Is") && name.length() > 2 && !name.equals("IsAlphabetic") && !name.equals("IsLetter") && !name.equals("IsDigit") && !name.equals("IsLowercase") && !name.equals("IsUppercase") && !name.equals("IsWhite_Space")) name = name.substring(2);
        CSet s = new Named(name);
        return neg ? new Not(s) : s;
    }

    private Node[] parseAtom() {
        char c = pattern.charAt(pos++);
        switch (c) {
        case '(': return parseGroup();
        case '[': return one(new SetN(parseClass()));
        case '.': return one(new Any(flag(DOTALL), flag(UNIX_LINES)));
        case '^': return one(new Bol(flag(MULTILINE)));
        case '$': return one(new Eol(flag(MULTILINE)));
        case '*': case '+': case '?': throw err("Dangling meta character '" + c + "'", pos - 1);
        case '{': throw err("Illegal repetition", pos - 1);
        case '\\': return parseEscape();
        }
        return one(new Ch(c, flag(CASE_INSENSITIVE)));
    }
    private Node[] parseEscape() {
        if (!more()) throw err("Unexpected internal error", pos);
        char c = pattern.charAt(pos++);
        CSet s = named(c);
        if (s != null) return one(new SetN(s));
        if (c == 'p' || c == 'P') return one(new SetN(property(c == 'P')));
        switch (c) {
        case 'b': return one(new WordB(false));
        case 'B': return one(new WordB(true));
        case 'A': case 'G': return one(new Edge(0));
        case 'z': return one(new Edge(1));
        case 'Z': return one(new Edge(2));
        case 'R': {
            Node[] a = { new Ch('\r', false), new Ch('\n', false) };
            a[0].next = a[1];
            Node join = new Join();
            Node[] alts = { a[0], new SetN(new Named("v")) };
            a[1].next = join; alts[1].next = join;
            return new Node[] { new Branch(alts), join };
        }
        case 'Q': {
            int e = pattern.indexOf("\\E", pos);
            String lit = e < 0 ? pattern.substring(pos) : pattern.substring(pos, e);
            pos = e < 0 ? pattern.length() : e + 2;
            if (lit.length() == 0) return null;
            Node first = null, last = null;
            for (int i = 0; i < lit.length(); i++) { Node n = new Ch(lit.charAt(i), flag(CASE_INSENSITIVE)); if (first == null) first = n; else last.next = n; last = n; }
            if (lit.length() == 1) return one(first);
            return new Node[] { first, last };
        }
        case 'E': return null;
        case 'k': {
            if (!more() || peek() != '<') throw err("\\k is not followed by '<' for named capturing group", pos);
            int e = pattern.indexOf('>', pos);
            String nm = pattern.substring(pos + 1, e);
            pos = e + 1;
            Object g = names.get(nm);
            if (g == null) throw err("named capturing group <" + nm + "> does not exist", pos);
            return one(new Backref(((Integer) g).intValue(), flag(CASE_INSENSITIVE)));
        }
        }
        if (c >= '1' && c <= '9') {
            int n = c - '0';
            while (more() && peek() >= '0' && peek() <= '9' && n * 10 + (peek() - '0') <= groups) { n = n * 10 + (peek() - '0'); pos++; }
            return one(new Backref(n, flag(CASE_INSENSITIVE)));
        }
        int lit = literalEscape(c);
        if (lit >= 0) return one(new Ch((char) lit, flag(CASE_INSENSITIVE)));
        if ((c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z')) throw err("Illegal/unsupported escape sequence", pos - 1);
        return one(new Ch(c, flag(CASE_INSENSITIVE)));
    }

    private Node[] parseGroup() {
        int saveFlags = cflags;
        if (more() && peek() == '?') {
            pos++;
            char k = pattern.charAt(pos++);
            if (k == ':' || k == '=' || k == '!' || k == '>') {
                Node[] in = parseAlt();
                expectClose();
                cflags = saveFlags;
                if (k == ':') return in;
                if (k == '>') {
                    Atomic a = new Atomic();
                    AtomicEnd e = new AtomicEnd();
                    in[1].next = e; a.body = in[0];
                    return one(a);
                }
                Look l = new Look(k == '!', false);
                LookEnd e = new LookEnd();
                in[1].next = e; l.body = in[0];
                return one(l);
            }
            if (k == '<' && more() && (peek() == '=' || peek() == '!')) {
                boolean neg = pattern.charAt(pos++) == '!';
                Node[] in = parseAlt();
                expectClose();
                cflags = saveFlags;
                Look l = new Look(neg, true);
                LookEnd e = new LookEnd();
                in[1].next = e; l.body = in[0];
                return one(l);
            }
            if (k == '<') {
                int e = pattern.indexOf('>', pos);
                if (e < 0) throw err("named capturing group is missing trailing '>'", pos);
                String nm = pattern.substring(pos, e);
                pos = e + 1;
                int n = ++groups;
                names.put(nm, new Integer(n));
                return capture(n, saveFlags);
            }
            // inline flags: (?i) (?i-s) (?i:...)
            int on = 0, off = 0;
            boolean neg = false;
            pos--;
            for (;;) {
                char f = pattern.charAt(pos++);
                int bit = f == 'i' ? CASE_INSENSITIVE : f == 's' ? DOTALL : f == 'm' ? MULTILINE : f == 'x' ? COMMENTS : f == 'u' ? UNICODE_CASE : f == 'd' ? UNIX_LINES : f == 'U' ? UNICODE_CHARACTER_CLASS : 0;
                if (f == '-') { neg = true; continue; }
                if (bit == 0 && f != ')' && f != ':') throw err("Unknown inline modifier", pos - 1);
                if (f == ')') { cflags = (cflags | on) & ~off; return null; }
                if (f == ':') {
                    cflags = (cflags | on) & ~off;
                    Node[] in = parseAlt();
                    expectClose();
                    cflags = saveFlags;
                    return in;
                }
                if (neg) off |= bit; else on |= bit;
            }
        }
        int n = ++groups;
        return capture(n, saveFlags);
    }
    private Node[] capture(int n, int saveFlags) {
        Node[] in = parseAlt();
        expectClose();
        cflags = saveFlags;
        GStart s = new GStart(n);
        GEnd e = new GEnd(n);
        s.next = in[0];
        in[1].next = e;
        return new Node[] { s, e };
    }
    private void expectClose() {
        if (!more() || peek() != ')') throw err("Unclosed group", pattern.length());
        pos++;
    }

    private CSet parseClass() {
        boolean neg = false;
        if (more() && peek() == '^') { neg = true; pos++; }
        Union u = new Union();
        Ranges r = new Ranges(flag(CASE_INSENSITIVE));
        u.parts.add(r);
        CSet result = u;
        boolean first = true;
        for (;;) {
            if (!more()) throw err("Unclosed character class", pattern.length() - 1);
            char c = pattern.charAt(pos++);
            if (c == ']' && !first) break;
            first = false;
            if (c == '[') { u.parts.add(parseClass()); continue; }
            if (c == '&' && more() && peek() == '&') {
                pos++;
                CSet left = u;
                Union rest = new Union();
                // the right operand runs to the closing bracket
                Ranges rr = new Ranges(flag(CASE_INSENSITIVE));
                rest.parts.add(rr);
                Union saveU = u; Ranges saveR = r;
                u = rest; r = rr;
                CSet right = parseClassTail(rest, rr);
                u = saveU; r = saveR;
                result = new Both(left, right);
                break;
            }
            int lo;
            if (c == '\\') {
                if (!more()) throw err("Unclosed character class", pos);
                char e = pattern.charAt(pos++);
                CSet s = named(e);
                if (s != null) { u.parts.add(s); continue; }
                if (e == 'p' || e == 'P') { u.parts.add(property(e == 'P')); continue; }
                if (e == 'Q') { int q = pattern.indexOf("\\E", pos); String lit = q < 0 ? pattern.substring(pos) : pattern.substring(pos, q); pos = q < 0 ? pattern.length() : q + 2; for (int i = 0; i < lit.length(); i++) r.add(lit.charAt(i), lit.charAt(i)); continue; }
                int l = literalEscape(e);
                lo = l >= 0 ? l : e;
                if (l < 0 && ((e >= 'a' && e <= 'z') || (e >= 'A' && e <= 'Z'))) throw err("Illegal/unsupported escape sequence", pos - 1);
            } else lo = c;
            int hi = lo;
            if (more() && peek() == '-' && pos + 1 < pattern.length() && pattern.charAt(pos + 1) != ']' && pattern.charAt(pos + 1) != '[') {
                pos++;
                char d = pattern.charAt(pos++);
                if (d == '\\') {
                    char e = pattern.charAt(pos++);
                    int l = literalEscape(e);
                    hi = l >= 0 ? l : e;
                } else hi = d;
                if (hi < lo) throw err("Illegal character range", pos - 1);
            }
            r.add(lo, hi);
        }
        return neg ? new Not(result) : result;
    }
    /** the remainder of a class after && up to (and consuming) the closing bracket */
    private CSet parseClassTail(Union u, Ranges r) {
        for (;;) {
            if (!more()) throw err("Unclosed character class", pattern.length() - 1);
            char c = pattern.charAt(pos++);
            if (c == ']') return u;
            if (c == '[') { u.parts.add(parseClass()); continue; }
            int lo = c;
            if (c == '\\') {
                char e = pattern.charAt(pos++);
                CSet s = named(e);
                if (s != null) { u.parts.add(s); continue; }
                if (e == 'p' || e == 'P') { u.parts.add(property(e == 'P')); continue; }
                int l = literalEscape(e);
                lo = l >= 0 ? l : e;
            }
            int hi = lo;
            if (more() && peek() == '-' && pos + 1 < pattern.length() && pattern.charAt(pos + 1) != ']') { pos++; hi = pattern.charAt(pos++); }
            r.add(lo, hi);
        }
    }
}
