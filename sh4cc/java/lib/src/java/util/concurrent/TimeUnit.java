package java.util.concurrent;
public enum TimeUnit {
    NANOSECONDS(1L), MICROSECONDS(1000L), MILLISECONDS(1000000L), SECONDS(1000000000L), MINUTES(60000000000L), HOURS(3600000000000L), DAYS(86400000000000L);
    private final long ns;
    TimeUnit(long ns) { this.ns = ns; }
    public long toNanos(long d) { return d * ns; }
    public long toMicros(long d) { return d * ns / 1000L; }
    public long toMillis(long d) { return ns >= 1000000L ? d * (ns / 1000000L) : d * ns / 1000000L; }
    public long toSeconds(long d) { return ns >= 1000000000L ? d * (ns / 1000000000L) : d * ns / 1000000000L; }
    public long toMinutes(long d) { return d * ns / 60000000000L; }
    public long toHours(long d) { return d * ns / 3600000000000L; }
    public long toDays(long d) { return d * ns / 86400000000000L; }
    public long convert(long d, TimeUnit u) { return u.toNanos(d) / ns; }
    public void sleep(long d) throws InterruptedException { long ms = toMillis(d); if (ms > 0) Thread.sleep(ms); }
}
