/* entry of the simulator test programs (kept apart: an __asm__ .data.l reference to a symbol in
 * the same object does not relocate) */
__asm__ void sim_start(void)
{
    "        mov.l   @(entry,pc),r0"
    "        jsr     @r0"
    "        nop"
    "        mov     r0,r4"
    "        mov     #1,r3"
    "        trapa   #34"
    "        .align  4"
    "entry:  .data.l _crt_main"
}
