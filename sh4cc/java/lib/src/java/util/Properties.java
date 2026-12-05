package java.util;
public class Properties extends Hashtable<Object, Object> {
    protected Properties defaults;
    public Properties() { super(); }
    public Properties(Properties d) { super(); defaults = d; }
    public Object setProperty(String k, String v) { return put(k, v); }
    public String getProperty(String k) { Object o = get(k); String s = o instanceof String ? (String) o : null; return s == null && defaults != null ? defaults.getProperty(k) : s; }
    public String getProperty(String k, String d) { String s = getProperty(k); return s == null ? d : s; }
    public Enumeration<?> propertyNames() { Hashtable<Object, Object> h = new Hashtable<Object, Object>(); if (defaults != null) { Enumeration e = defaults.propertyNames(); while (e.hasMoreElements()) { Object k = e.nextElement(); h.put(k, defaults.get(k)); } } Enumeration e2 = keys(); while (e2.hasMoreElements()) { Object k = e2.nextElement(); h.put(k, get(k)); } return h.keys(); }
}
