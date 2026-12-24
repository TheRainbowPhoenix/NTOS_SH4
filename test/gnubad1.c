int f(int x) { __asm__ ("add #1,%0" : "+r"(x)); return x; } /* must be refused */
