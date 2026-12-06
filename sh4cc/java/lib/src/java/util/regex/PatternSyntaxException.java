package java.util.regex;
public class PatternSyntaxException extends IllegalArgumentException {
    private final String desc, pattern;
    private final int index;
    public PatternSyntaxException(String desc, String regex, int index) { super(desc); this.desc = desc; this.pattern = regex; this.index = index; }
    public int getIndex() { return index; }
    public String getDescription() { return desc; }
    public String getPattern() { return pattern; }
    public String getMessage() {
        StringBuffer sb = new StringBuffer(desc);
        if (index >= 0) { sb.append(" near index "); sb.append(index); }
        sb.append('\n'); sb.append(pattern);
        if (index >= 0) { sb.append('\n'); for (int i = 0; i < index; i++) sb.append(' '); sb.append('^'); }
        return sb.toString();
    }
}
