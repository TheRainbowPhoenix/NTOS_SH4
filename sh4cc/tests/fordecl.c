int main(void){ int s = 0; for (int i = 0; i < 5; i++) s += i; for (int i = 1; i < 3; i++) s += i*10; return s == 40 ? 0 : 1; }
