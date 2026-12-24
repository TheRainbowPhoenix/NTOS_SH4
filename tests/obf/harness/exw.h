/* bare-metal SCIF console + SH7305 performance counters (big endian) */
typedef unsigned char u8;
typedef unsigned short u16;
typedef unsigned int u32;
#define SCFSR  (*(volatile u16 *)0xa4410010)
#define SCFTDR (*(volatile u8 *)0xa441000c)
#define SCSCR  (*(volatile u16 *)0xa4410008)
#define SCSMR  (*(volatile u16 *)0xa4410000)
#define SCBRR  (*(volatile u8 *)0xa4410004)
#define SCFCR  (*(volatile u16 *)0xa4410018)
static void scif_init(void)
{
	SCSCR = 0;
	SCSMR = 0;
	SCBRR = 17;
	SCFCR = 0x06;
	SCFCR = 0x00;
	SCSCR = 0x30;
}
static void putc_(int c)
{
	while (!(SCFSR & 0x20)) {
	}
	SCFTDR = (u8)c;
	SCFSR = (u16)~0x60;
}
static void puts_(char *s)
{
	while (*s) {
		if (*s == '\n')
			putc_('\r');
		putc_(*s++);
	}
}
static void puthex(u32 v)
{
	int i;
	puts_("0x");
	for (i = 28; i >= 0; i -= 4)
		putc_("0123456789abcdef"[(v >> i) & 15]);
}
static void putdec(u32 v)
{
	char b[12];
	int n = 0;
	if (!v) {
		putc_('0');
		return;
	}
	while (v) {
		b[n++] = '0' + v % 10;
		v /= 10;
	}
	while (n)
		putc_(b[--n]);
}
/* performance counters: CCBR0 0xff200800, PMCTR0 0xfc100000, PMCAT 0xfc100008 */
#define CCBR0     (*(volatile u32 *)0xff200800)
#define PMCTR0    (*(volatile u32 *)0xfc100000)
#define PMCAT     (*(volatile u32 *)0xfc100008)
#define EV_CYCLES 0x200
#define EV_INSN   0x202
static void perf_start(u32 ev)
{
	CCBR0 = (ev << 6) | 9;
	PMCAT = 2;
}
static u32 perf_read(void)
{
	return PMCTR0;
}
