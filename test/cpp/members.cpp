extern "C" int printf(const char*,...);
struct W { int a; typedef void (W::*P)(); }; struct Ent { int m; W::P f; };
struct H : W { void on(); void off(); static const Ent t[]; };
const Ent H::t[] = { {1, (W::P)&H::on}, {2, (W::P)&H::off}, {0,0} };
void H::on() { printf("on %d\n", a); }
void H::off() { printf("off %d\n", a); }
int main(){ H h; h.a=5; for(const Ent*e=H::t;e->m;e++) (h.*e->f)(); return 0; }
