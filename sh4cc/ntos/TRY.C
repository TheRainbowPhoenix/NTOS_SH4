int write(int fd, char *buffer, int count);
void say(char *s)
{
    int n = 0;
    while (s[n])
        n++;
    write(1, s, n);
}
int main(void)
{
    say("compiled and linked on the device\n");
    return 0;
}
