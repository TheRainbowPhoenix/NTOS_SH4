/* ECHO: prints its arguments, separated by spaces.  The cmd.exe echo is a built-in, so a program that starts "echo"
 * (java.lang.ProcessBuilder, a test script) needs a real program. */
#include <stdio.h>

int main(int argc, char **argv)
{
    int i;
    for (i = 1; i < argc; i++) {
        if (i > 1) putchar(' ');
        fputs(argv[i], stdout);
    }
    putchar('\n');
    return 0;
}
