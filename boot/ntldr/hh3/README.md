# ntldr.hh3 (ClassPad) - not written yet (milestone M1)

Needs the Hollyhock SDK to produce an .hh3, which was not available here.
What it must do before calling `NtldrBoot(BOARD_CP400, image, size)`:

1. load `NEPTUNE.IMG` through the Casio OS file calls, into RAM outside
   0x8C800000-0x8CF00000 (or link it into the .hh3 if the size limit allows);
2. make the last Casio OS call, then mask interrupts (SR.IMASK = 15, BL = 0);
3. stop DMA and the timers the OS left running, and mask the INTC;
4. write back the operand cache and invalidate the instruction cache;
5. jump here with the stack outside the OS region. There is no way back.
