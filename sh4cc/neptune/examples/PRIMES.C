/* PRIMES.C: plain stdio (no conio) - a sieve plus a little floating point.
 * float and double are both 32-bit IEEE on Neptune. */
#include <stdio.h>
#include <math.h>

#define LIMIT 200
static char composite[LIMIT + 1];

int main(void)
{
    int i, j, count = 0;
    double sum = 0;
    for (i = 2; i <= LIMIT; i++) {
        if (composite[i])
            continue;
        count++;
        sum += sqrt((double)i);
        printf("%d ", i);
        for (j = i * 2; j <= LIMIT; j += i)
            composite[j] = 1;
    }
    printf("\n%d primes up to %d, sum of square roots %.3f\n", count, LIMIT, sum);
    return 0;
}
