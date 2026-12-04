/* Entry shim for Windows-style programs: the loader calls main(), which calls WinMain. */
#include <windows.h>
int main(int argc, char **argv)
{
    return WinMain(1, 0, "", SW_SHOWDEFAULT);
}
