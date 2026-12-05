package java.util;
public final class Locale {
    public static final Locale US = new Locale("en", "US"), ENGLISH = new Locale("en", ""), ROOT = new Locale("", ""), UK = new Locale("en", "GB"), FRANCE = new Locale("fr", "FR"), GERMANY = new Locale("de", "DE");
    private String lang, country;
    public Locale(String l) { this(l, ""); }
    public Locale(String l, String c) { lang = l.toLowerCase(); country = c.toUpperCase(); }
    public static Locale getDefault() { return US; }
    public String getLanguage() { return lang; }
    public String getCountry() { return country; }
    public String toString() { return country.length() == 0 ? lang : lang + "_" + country; }
    public boolean equals(Object o) { return o instanceof Locale && o.toString().equals(toString()); }
    public int hashCode() { return toString().hashCode(); }
}
