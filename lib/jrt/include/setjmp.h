#ifndef _SETJMP_H
#define _SETJMP_H
typedef int jmp_buf[16];
int setjmp(int *buf) __attribute__((returns_twice));
void longjmp(int *buf, int val) __attribute__((noreturn));
#endif
