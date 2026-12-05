#ifndef _SETJMP_H
#define _SETJMP_H
typedef int jmp_buf[16];
int setjmp(int *buf);
void longjmp(int *buf, int val);
#endif
