static char heap[65536]; static unsigned hp;
void *malloc(unsigned n) { void *p = heap + hp; hp += (n + 7) & ~7u; return p; }
void free(void *p) { }
