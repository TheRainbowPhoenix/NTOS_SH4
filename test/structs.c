/* Structures: values in initializers, long rows of arguments, &(T){ } in static data. Same text as the PC's. */
int printf(const char *, ...);
typedef struct T { int k; struct T *p; short v[3]; } T;
T *a = &(T){ .k = 5, .p = &(T){ 7, 0, {1,2,3} }, .v = {4,5,6} };
int after = 9;
struct { T *q; int z; } s = { &(T){ 11 }, 12 };
int *l = (int[]){ 21, 22 };
int literals(void){ printf("%d %d %d %d %d %d %d %d\n", a->k, a->p->k, a->p->v[2], a->v[1], after, s.q->k, s.z, l[1]); return 0; }
#define N 40
typedef struct { int w[N]; } Op;
int sum(Op *o, int n){ int i,s=0; int *p=o->w; for(i=0;i<n*N;i++) s=s*31+p[i]; return s; }
int emit(void *f, int id, Op *o, int n){ return sum(o,n)+id; }
int mir4(void *f, int id, Op a, Op b, Op c, Op d) { Op ops[4] = {a,b,c,d}; return emit(f, id, ops, 4); }
int pass(int id, Op a, Op b, Op c, Op d){ return mir4(0, id+1, d, c, b, a); }
int rows(void){ Op a,b,c,d; int i; for(i=0;i<N;i++){a.w[i]=i;b.w[i]=i*7+1000000;c.w[i]=-i*91;d.w[i]=i*i;} printf("%d %d\n", mir4(0,5,a,b,c,d), pass(6,a,b,c,d)); return 0; }
typedef struct { short x, y; } P; typedef struct { P a, b; int n; char s[4]; } R; typedef struct { int f:3, g:5; int h; } B;
P mk(int a){ P p = {a, a+1}; return p; }
int values(void){ int k = 3; P p = mk(1), q = {8, 9}; R r = { p, q, 5, "ab" }; R u[2] = { p, 1, k, 6, "cd", { {k, 2}, mk(20), k*2 } }; R v = { k, k+1, q, 7 }; P w[] = { p, q, mk(30), 5, k }; B b[2] = { 1, 2, k, 3, 4, k+1 };
printf("%d %d %d %d %d %s\n", r.a.x, r.a.y, r.b.x, r.b.y, r.n, r.s);
printf("%d %d %d %d %d %s %d %d %d %d %d\n", u[0].a.y, u[0].b.x, u[0].b.y, u[0].n, 0, u[0].s, u[1].a.x, u[1].a.y, u[1].b.x, u[1].b.y, u[1].n);
printf("%d %d %d %d %d\n", v.a.x, v.a.y, v.b.x, v.b.y, v.n);
printf("%d: %d %d %d %d %d\n", (int)(sizeof w/sizeof *w), w[0].y, w[1].x, w[2].y, w[3].x, w[3].y);
printf("%d %d %d %d %d %d\n", b[0].f, b[0].g, b[0].h, b[1].f, b[1].g, b[1].h); return 0; }
int main(void)
{
	literals();
	rows();
	values();
	return 0;
}
