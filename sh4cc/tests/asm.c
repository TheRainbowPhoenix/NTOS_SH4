/* __asm__ functions (not valid host C: expected output is in asm.expected_ref) */
int write(int fd, char *buffer, int count);
void show(int v)
{
    char t[12];
    int i = 11;
    t[i] = 10;
    do {
        t[--i] = '0' + v % 10;
        v /= 10;
    } while (v);
    write(1, t + i, 12 - i);
}
__asm__ int dot(const int *x, const int *y, int n){
    "        mov     #0,r0"
    "loop:   mov.l   @r4+,r1"
    "        mov.l   @r5+,r2"
    "        mul.l   r2,r1"
    "        sts     macl,r1"
    "        dt      r6"
    "        bf/s    loop"
    "        add     r1,r0     ; delay slot"
    "        rts"
    "        nop"} __asm__ int magic(void){"        mov.l   @(value,pc),r0"
                                           "        rts"
                                           "        nop"
                                           "        .align  4"
                                           "value:  .data.l H'12345"} int a[4] = {
    1,
    2,
    3,
    4
};
int b[4] = {5, 6, 7, 8};
int main(void)
{
    show(dot(a, b, 4));
    show(magic());
    show(dot(a, a, 4) + 1);
    return 0;
}
