/* Runtime for the host simulator (sh4sim): system calls are trapa #34 with the number in r3. */
int main(int argc, char **argv);
__asm__ void sim_start(void){"        mov.l   @(entry,pc),r0"
                             "        jsr     @r0"
                             "        nop"
                             "        mov     r0,r4"
                             "        mov     #1,r3"
                             "        trapa   #34"
                             "        .align  4"
                             "entry:  .data.l _main"} __asm__ void exit(int status){
    "        mov     #1,r3"
    "        trapa   #34"} __asm__ int read(int fd, char *buffer, int count){
    "        mov     #3,r3"
    "        trapa   #34"
    "        rts"
    "        nop"} __asm__ int write(int fd, char *buffer, int count){
    "        mov     #4,r3"
    "        trapa   #34"
    "        rts"
    "        nop"} __asm__ int open(char *path, int flags,
                                    int mode){"        mov     #5,r3"
                                              "        trapa   #34"
                                              "        rts"
                                              "        nop"} __asm__ int close(int fd){
    "        mov     #6,r3"
    "        trapa   #34"
    "        rts"
    "        nop"} __asm__ int unlink(char *path){"        mov     #7,r3"
                                                  "        trapa   #34"
                                                  "        rts"
                                                  "        nop"}
