/* Assembles every entry of vectors.h (the asmsh.exe oracle sweep) with asm/sh4enc.c.
 *   make vectors VECTORS=/directory/containing/vectors.h
 */
#include <stdio.h>
#include <string.h>
#include "vectors.h"
#include "../asm/sh4enc.c"
/* the sweep's labels: sw_lit* is the literal right after the instruction, sw_target the next one */
int sh4_label(char *name)
{
    if (!strncmp(name, "sw_lit", 6))
        return 4 & ~3;
    if (!strncmp(name, "sw", 2))
        return 2;
    return -1;
}
int main(void)
{
    int i;
    int ok = 0;
    int bad = 0;
    for (i = 0; i < V_COUNT; i++) {
        char text[200];
        int words[2] = {0, 0};
        int n;
        strcpy(text, V_TEXT + V_OFF[i]);
        n = sh4_encode(text, 0, words);
        if (n == V_NW[i] && words[0] == V_W0[i] && (n < 2 || words[1] == V_W1[i]))
            ok++;
        else if (bad++ < 20) {
            printf("#%d '%s' recorded %04X", i, V_TEXT + V_OFF[i], V_W0[i]);
            if (V_NW[i] > 1)
                printf(" %04X", V_W1[i]);
            printf(", got %04X (%d word)\n", words[0], n);
        }
    }
    printf("%d of %d match, %d differ\n", ok, V_COUNT, bad);
    return 0;
}
