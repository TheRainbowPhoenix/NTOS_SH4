/* Entry shim for Windows-style programs: the loader calls main(), which calls WinMain with the command line
 * (without the program's own name, as Windows does). */
#include <windows.h>
int main(int argc, char **argv)
{
    static char line[130];
    int i, n = 0;
    line[0] = 0;
    for (i = 1; i < argc && n < 120; i++) {
        const char *a = argv[i];
        if (i > 1) line[n++] = ' ';
        while (*a && n < 126) line[n++] = *a++;
    }
    line[n] = 0;
    return WinMain(1, 0, line, SW_SHOWDEFAULT);
}
