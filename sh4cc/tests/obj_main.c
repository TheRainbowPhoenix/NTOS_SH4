int write(int fd, char *buffer, int count);
int asm_sum(int n);
int asm_call(int x);
extern char *asm_names[2];
extern int asm_buffer[16];
int c_table[5] = {1, 2, 4, 8, 16};
int c_scale(int x)
{
    return x * 3;
}
static void show(int v)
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
int main(void)
{
    int i;
    int total = 0;
    show(asm_sum(5));
    show(asm_call(7));
    write(1, asm_names[1], 2);
    write(1, "\n", 1);
    for (i = 0; i < 16; i++) {
        asm_buffer[i] += i;
        total += asm_buffer[i];
    }
    show(total);
    return 0;
}
