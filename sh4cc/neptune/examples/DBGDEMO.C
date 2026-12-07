/* DBGDEMO.C: try the on-device debugger.   cc -g dbgdemo   then   dbgdemo
 *   dbg> r  i  s  n  b _fib  c  bt  x ... (see the top of \TC\SRC\DBG.C or the Neptune notes) */
#include <stdio.h>
#include <dbg.h>

int fib(int n)
{
    if (n < 2)
        return n;
    return fib(n - 1) + fib(n - 2);
}

int main(void)
{
    int i, total = 0;
    for (i = 1; i <= 6; i++)
        total += fib(i);
    printf("sum of fib(1..6) = %d\n", total);
    dbg_break();
    return total == 33 ? 0 : 1;
}
