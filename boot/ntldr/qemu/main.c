/* stage0 for qemu-system-sh4eb -M r2d -kernel. It also plays "the host": a
 * RAM file system behind the same bridge the ClassPad and EX-word loaders
 * use, so the world switch and the file gate are exercised on every boot. */
#include "../ntldr.h"
#include "../../../host/stage.h"
extern const UCHAR boot_image[], boot_image_end[];
HOST_VOLUME *TestHostVolume(void);

#define MARK_VBR 0x8C001000u

static void print(const char *s) { while (*s) HalDebugPutc(*s++); }
static void number(ULONG v)
{
    char d[12];
    int n = 0;
    do d[n++] = (char)('0' + v % 10); while (v /= 10);
    while (n) HalDebugPutc(d[--n]);
}

void stage_main(void)
{
    *(volatile USHORT *)0xFFE80008 = 0x30;      /* SCIF: enable TX and RX */
    BOOT_REQUEST r = { BOARD_QEMU_SH4EB, boot_image, (ULONG)(boot_image_end - boot_image), 0, 0, 0 };
    HOST_VOLUME *v = TestHostVolume();
    /* something recognisable that the world switch must put back */
    ULONG vbr;
    __asm__ volatile("ldc %0,vbr" : : "r"(MARK_VBR));
    HostBoot(&r, v, HOST_TEST, "test host (RAM)", 0);
    __asm__ volatile("stc vbr,%0" : "=r"(vbr));
    print("\r\nstage0: back in the host. VBR ");
    print(vbr == MARK_VBR ? "restored" : "WRONG");
    print(", host opens ");
    number(v->opens);
    print(", closes ");
    number(v->closes);
    print(v->opens == v->closes && !v->poisoned ? " (none left open)\r\n" : " LEAK OR POISONED\r\n");
    for (;;) __asm__ volatile("sleep");
}
