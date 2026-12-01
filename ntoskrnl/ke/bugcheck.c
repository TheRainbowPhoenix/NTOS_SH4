#include <ntosp.h>

void KeBugCheck(ULONG code, ULONG_PTR p1, ULONG_PTR p2, ULONG_PTR p3)
{
    char line[96];
    HalDisableInterrupts();
    InbvSetBottomReserve(0);
    InbvSetColor(0x1F);
    InbvClear();
    InbvDisplayString("\nA problem has been detected and Neptune\nhas stopped.\n\n");
    rtl_snprintf(line, sizeof(line), "*** STOP: 0x%08X\n(0x%08X,\n 0x%08X,\n 0x%08X)\n\n",
                 code, (ULONG)p1, (ULONG)p2, (ULONG)p3);
    InbvDisplayString(line);
    InbvDisplayString("Reset the device to restart.\n");
    for (;;) HalHalt(ShutdownNoReboot);
}
