/* From the vxGOS work: compound literals at file scope, __auto_type, __asm__ statements. */
int printf(const char*,...);
typedef struct T { int k; struct T *p; } T;
int *one = &(int){5};
T *a = &(T){ 1, &(T){ 2, 0 } };
int *l = (int[]){ 21, 22, 23 };
struct { int *q; int n; } tab[2] = { { (int[]){1,2}, 2 }, { (int[]){3,4,5}, 3 } };
char *s = (char[]){"text"};
int last = 77;
int literals(void){ printf("%d %d %d %d %d %d %s %d\n", *one, a->k, a->p->k, l[2], tab[0].q[1], tab[1].q[2], s, last); return 0; }
typedef struct { int a; short b[3]; } AS;
#define MAX(a,b) ({ __auto_type _a = (a); __auto_type _b = (b); _a > _b ? _a : _b; })
int forty(void){ return 40; }
int autos(void){ AS s = { 1, {2,3,4} }; char text[] = "hey"; unsigned char c = 250; long long big = 0x123456789LL;
 __auto_type t = s; __auto_type p = text; __auto_type q = &s; __auto_type n = forty() + 2; __auto_type g = 2.5f; __auto_type b = big; __auto_type cc = c;
 cc += 10; t.b[1] = 9; q->a = 7; b++;
 printf("%d %d %s %d %d %d %d %x %x %d %d %d\n", t.a, t.b[1], p, s.a, s.b[1], n, (int)(g*4), (unsigned)(b>>32), (unsigned)b, cc, MAX(forty(), n), (int)MAX(1.5f, g)); return 0; }
static inline unsigned pc_sp(void){ unsigned v; __asm__ volatile ("mov r15,%0" : "=r"(v)); return v; }
int g; char small; int arr[3];
int asms(void){ int i, k = 5; unsigned a = pc_sp();
 __asm__ volatile ("nop" : : : "memory"); __asm__ volatile ("nop; nop\n nop"); __asm__ ("nop" : : : "cc", "t", "macl", "r7");
 for (i = 0; i < 3; i++) __asm__ volatile ("mov #7,%0\n add #1,%0" : "=r"(arr[i]));
 __asm__ ("mov #100,%0" : "=r" (g) : : "r1", "memory"); __asm__ ("mov #-2,%0" : "=r" (small));
 if (k) __asm__ volatile ("mov #3,%0" : "=r"(k)); else __asm__("nop");
 printf("%d %d %d %d %d %d\n", a > 1000, arr[0]+arr[1]+arr[2], g, small, k, i); return 0; }
int late(void){ int x; __asm__ ("mov #100,%0" : "=r" (x)); return x; }
int main(void) { literals(); autos(); asms(); return late() != 100; }
