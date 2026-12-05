package java.util;
public class Date implements Comparable<Date>, java.io.Serializable, Cloneable {
    private long t;
    public Date() { t = System.currentTimeMillis(); }
    public Date(long ms) { t = ms; }
    public long getTime() { return t; }
    public void setTime(long ms) { t = ms; }
    public boolean before(Date d) { return t < d.t; }
    public boolean after(Date d) { return t > d.t; }
    public int compareTo(Date d) { return t < d.t ? -1 : (t == d.t ? 0 : 1); }
    public boolean equals(Object o) { return o instanceof Date && ((Date) o).t == t; }
    public int hashCode() { return (int) t ^ (int) (t >> 32); }
    public Object clone() { return new Date(t); }
    /* UTC, "Thu Jan 01 00:00:00 UTC 1970" */
    public String toString() {
        long days = (t >= 0 ? t / 86400000L : -((-t + 86399999L) / 86400000L)); long ms = t - days * 86400000L;
        int dow = (int) ((days + 4) % 7); if (dow < 0) dow += 7;
        long z = days + 719468; long era = (z >= 0 ? z : z - 146096) / 146097; long doe = z - era * 146097;
        long yoe = (doe - doe / 1460 + doe / 36524 - doe / 146096) / 365; long y = yoe + era * 400; long doy = doe - (365 * yoe + yoe / 4 - yoe / 100);
        long mp = (5 * doy + 2) / 153; long d = doy - (153 * mp + 2) / 5 + 1; long m = mp < 10 ? mp + 3 : mp - 9; if (m <= 2) y++;
        String[] dn = { "Sun", "Mon", "Tue", "Wed", "Thu", "Fri", "Sat" }; String[] mn = { "Jan", "Feb", "Mar", "Apr", "May", "Jun", "Jul", "Aug", "Sep", "Oct", "Nov", "Dec" };
        int h = (int) (ms / 3600000), mi = (int) (ms / 60000 % 60), s = (int) (ms / 1000 % 60);
        return dn[dow] + " " + mn[(int) m - 1] + " " + (d < 10 ? "0" : "") + d + " " + (h < 10 ? "0" : "") + h + ":" + (mi < 10 ? "0" : "") + mi + ":" + (s < 10 ? "0" : "") + s + " UTC " + y;
    }
}
