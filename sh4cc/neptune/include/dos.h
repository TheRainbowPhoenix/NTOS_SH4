#ifndef _DOS_H
#define _DOS_H
struct date { int da_year; char da_day; char da_mon; };
struct time { unsigned char ti_min, ti_hour, ti_hund, ti_sec; };
void delay(unsigned milliseconds);
void sleep(unsigned seconds);
void sound(unsigned frequency);
void nosound(void);
void getdate(struct date *d);
void gettime(struct time *t);
int _osmajor_value(void);
#define _osmajor 5
#define _osminor 0
#define FA_RDONLY 0x01
#define FA_HIDDEN 0x02
#define FA_SYSTEM 0x04
#define FA_LABEL 0x08
#define FA_DIREC 0x10
#define FA_ARCH 0x20
/* Borland pseudo-registers.  They are ordinary globals here; geninterrupt() emulates the few
 * DOS services programs ask for (see libc_io.c).  SH4 is big-endian here, so the low byte of a
 * 16-bit register sits at offset 3 of its int. */
extern unsigned int _AX, _BX, _CX, _DX, _SI, _DI, _ES, _DS, _FLAGS;
#define _AL (*((unsigned char *)&_AX + 3))
#define _AH (*((unsigned char *)&_AX + 2))
#define _BL (*((unsigned char *)&_BX + 3))
#define _BH (*((unsigned char *)&_BX + 2))
#define _CL (*((unsigned char *)&_CX + 3))
#define _CH (*((unsigned char *)&_CX + 2))
#define _DL (*((unsigned char *)&_DX + 3))
#define _DH (*((unsigned char *)&_DX + 2))
void geninterrupt(int number);
/* int86() and friends: SH4 is big-endian, so the byte view is ah,al,bh,bl,... over 16-bit words */
struct WORDREGS { unsigned short ax, bx, cx, dx, si, di, cflag, flags; };
struct BYTEREGS { unsigned char ah, al, bh, bl, ch, cl, dh, dl; };
union REGS { struct WORDREGS x; struct BYTEREGS h; };
struct SREGS { unsigned short es, cs, ss, ds; };
int int86(int number, union REGS *in, union REGS *out);
int int86x(int number, union REGS *in, union REGS *out, struct SREGS *seg);
int intdos(union REGS *in, union REGS *out);
#define MK_FP(seg, ofs) ((void *)(((unsigned long)(seg) << 4) + (ofs)))
#define FP_SEG(p) ((unsigned)((unsigned long)(p) >> 4))
#define FP_OFF(p) ((unsigned)((unsigned long)(p) & 15))
#endif
