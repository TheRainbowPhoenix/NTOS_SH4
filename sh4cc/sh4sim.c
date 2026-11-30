/* Host-side test simulator: only the SH4 subset SH4CC emits (big-endian). Not part of the compiler.
 */
#include <stdio.h>
#include <stdlib.h>
#include <stdint.h>
#include <string.h>
#include <fcntl.h>
#include <unistd.h>
#define BASE 0x8C000000u
#define SIZE (32u << 20)
static uint8_t M[SIZE];
static uint32_t R[16], pc, pr, macl, T, Q, Mb;
static uint64_t count;
static uint32_t low_sp = ~0u;
static uint8_t *at(uint32_t a, int n)
{
    if (a - BASE > SIZE - n) {
        fprintf(stderr, "bad address %08x pc=%08x\n", a, pc);
        exit(99);
    }
    if (a & (n - 1)) {
        fprintf(stderr, "unaligned %08x pc=%08x\n", a, pc);
        exit(98);
    }
    return M + (a - BASE);
}
static uint32_t rd(uint32_t a, int n)
{
    uint8_t *p = at(a, n);
    uint32_t v = 0;
    for (int i = 0; i < n; i++)
        v = v << 8 | p[i];
    return v;
}
static void wr(uint32_t a, int n, uint32_t v)
{
    uint8_t *p = at(a, n);
    for (int i = n - 1; i >= 0; i--) {
        p[i] = v;
        v >>= 8;
    }
}
static void bad(uint16_t op)
{
    fprintf(stderr, "illegal op %04x at %08x\n", op, pc);
    exit(97);
}
static void step(uint32_t cur, int slot)
{
    uint16_t op = rd(cur, 2);
    int n = op >> 8 & 15, m = op >> 4 & 15, d = op & 15, i8 = (int8_t)op;
    uint32_t t, next = cur + 2, tgt = 0;
    int br = 0;
    count++;
    if (R[15] < low_sp)
        low_sp = R[15];
    switch (op >> 12) {
        case 0:
            if (op == 0x0009) {
            } else if (op == 0x000B) {
                br = 1;
                tgt = pr;
            } else if (op == 0x0019) {
                Q = Mb = T = 0;
            } else if ((op & 255) == 0x29)
                R[n] = T;
            else if ((op & 255) == 0x1A)
                R[n] = macl;
            else if ((op & 255) == 0x23) {
                br = 1;
                tgt = cur + 4 + R[n];
            } else if ((op & 255) == 0x03) {
                br = 1;
                pr = cur + 4;
                tgt = cur + 4 + R[n];
            } else if (d == 7)
                macl = R[n] * R[m];
            else if (d >= 4 && d <= 6)
                wr(R[0] + R[n], 1 << (d - 4), R[m]);
            else if (d == 12)
                R[n] = (uint32_t)(int8_t)rd(R[0] + R[m], 1);
            else if (d == 13)
                R[n] = (uint32_t)(int16_t)rd(R[0] + R[m], 2);
            else if (d == 14)
                R[n] = rd(R[0] + R[m], 4);
            else
                bad(op);
            break;
        case 2:
            if (d < 3) {
                int s = 1 << d;
                t = R[m];
                if (m == n)
                    t = R[m];
                R[n] -= 0;
                wr(d == 0 ? R[n] : R[n], s, t);
            } else if (d >= 4 && d <= 6) {
                int s = 1 << (d - 4);
                t = R[m];
                R[n] -= s;
                wr(R[n], s, t);
            } else if (d == 8)
                T = !(R[n] & R[m]);
            else if (d == 9)
                R[n] &= R[m];
            else if (d == 10)
                R[n] ^= R[m];
            else if (d == 11)
                R[n] |= R[m];
            else
                bad(op);
            break;
        case 3:
            if (d == 0)
                T = R[n] == R[m];
            else if (d == 2)
                T = R[n] >= R[m];
            else if (d == 3)
                T = (int32_t)R[n] >= (int32_t)R[m];
            else if (d == 6)
                T = R[n] > R[m];
            else if (d == 7)
                T = (int32_t)R[n] > (int32_t)R[m];
            else if (d == 8)
                R[n] -= R[m];
            else if (d == 12)
                R[n] += R[m];
            else if (d == 10) {
                uint64_t v = (uint64_t)R[n] - R[m] - T;
                R[n] = (uint32_t)v;
                T = (v >> 32) & 1;
            } else if (d == 14) {
                uint64_t v = (uint64_t)R[n] + R[m] + T;
                R[n] = (uint32_t)v;
                T = v >> 32;
            } else if (d == 4) {
                uint32_t oq = Q, rm = R[m], before, carry;
                Q = R[n] >> 31;
                R[n] = R[n] << 1 | T;
                before = R[n];
                if (oq == Mb) {
                    R[n] -= rm;
                    carry = R[n] > before;
                } else {
                    R[n] += rm;
                    carry = R[n] < before;
                }
                Q ^= Mb ^ carry;
                T = Q == Mb;
            } else
                bad(op);
            break;
        case 4:
            if ((op & 255) == 0x10) {
                T = --R[n] == 0;
            } else if ((op & 255) == 0x28)
                R[n] <<= 16;
            else if ((op & 255) == 0x19)
                R[n] >>= 8;
            else if ((op & 255) == 0x29)
                R[n] >>= 16;
            else if ((op & 255) == 0x21) {
                T = R[n] & 1;
                R[n] = (uint32_t)((int32_t)R[n] >> 1);
            } else if ((op & 255) == 0x0B) {
                br = 1;
                pr = cur + 4;
                tgt = R[n];
            } else if ((op & 255) == 0x2B) {
                br = 1;
                tgt = R[n];
            } else if ((op & 255) == 0x18)
                R[n] <<= 8;
            else if ((op & 255) == 0x22) {
                R[n] -= 4;
                wr(R[n], 4, pr);
            } else if ((op & 255) == 0x26) {
                pr = rd(R[n], 4);
                R[n] += 4;
            } else if ((op & 255) == 0x00) {
                T = R[n] >> 31;
                R[n] <<= 1;
            } else if ((op & 255) == 0x01) {
                T = R[n] & 1;
                R[n] >>= 1;
            } else if ((op & 255) == 0x08)
                R[n] <<= 2;
            else if ((op & 255) == 0x09)
                R[n] >>= 2;
            else if ((op & 255) == 0x15)
                T = (int32_t)R[n] > 0;
            else if ((op & 255) == 0x11)
                T = (int32_t)R[n] >= 0;
            else if ((op & 255) == 0x24) {
                t = R[n] >> 31;
                R[n] = R[n] << 1 | T;
                T = t;
            } else if (d == 12 || d == 13) {
                int32_t s = R[m];
                if (s >= 0)
                    R[n] <<= s & 31;
                else if (!(s & 31))
                    R[n] = d == 12 ? (uint32_t)((int32_t)R[n] >> 31) : 0;
                else {
                    int k = 32 - (s & 31);
                    R[n] = d == 12 ? (uint32_t)((int32_t)R[n] >> k) : R[n] >> k;
                }
            } else
                bad(op);
            break;
        case 1:
            wr(R[n] + d * 4, 4, R[m]);
            break;
        case 5:
            R[n] = rd(R[m] + d * 4, 4);
            break;
        case 13:
            R[n] = rd((cur & ~3u) + 4 + (op & 255) * 4, 4);
            break;
        case 6:
            if (d < 3) {
                int s = 1 << d;
                t = rd(R[m], s);
                R[n] = d == 0 ? (uint32_t)(int8_t)t : d == 1 ? (uint32_t)(int16_t)t : t;
            } else if (d == 3)
                R[n] = R[m];
            else if (d == 8)
                R[n] = (R[m] & 0xffff0000u) | ((R[m] & 255) << 8) | ((R[m] >> 8) & 255);
            else if (d == 9)
                R[n] = R[m] << 16 | R[m] >> 16;
            else if (d == 10) {
                t = 0u - R[m] - T;
                T = (R[m] || T);
                R[n] = t;
            } else if (d >= 4 && d <= 6) {
                int s = 1 << (d - 4);
                t = rd(R[m], s);
                if (d == 4)
                    t = (uint32_t)(int8_t)t;
                if (d == 5)
                    t = (uint32_t)(int16_t)t;
                R[m] += s;
                R[n] = t;
            } else if (d == 7)
                R[n] = ~R[m];
            else if (d == 11)
                R[n] = -R[m];
            else if (d == 12)
                R[n] = (uint8_t)R[m];
            else if (d == 13)
                R[n] = (uint16_t)R[m];
            else if (d == 14)
                R[n] = (int8_t)R[m];
            else if (d == 15)
                R[n] = (int16_t)R[m];
            else
                bad(op);
            break;
        case 7:
            R[n] += i8;
            break;
        case 8:
            if (n == 8)
                T = R[0] == (uint32_t)i8;
            else if (n == 13 || n == 15) {
                if ((n == 13) == (T != 0)) {
                    br = 1;
                    tgt = cur + 4 + i8 * 2;
                }
            } else if (n == 0 || n == 1)
                wr(R[m] + d * (n + 1), n + 1, R[0]);
            else if (n == 4)
                R[0] = (uint32_t)(int8_t)rd(R[m] + d, 1);
            else if (n == 5)
                R[0] = (uint32_t)(int16_t)rd(R[m] + d * 2, 2);
            else if (n == 9 || n == 11) {
                if ((n == 9) == (T != 0)) {
                    pc = cur + 4 + i8 * 2;
                    return;
                }
            } else
                bad(op);
            break;
        case 9:
            R[n] = (uint32_t)(int16_t)rd(cur + 4 + (op & 255) * 2, 2);
            break;
        case 10:
            br = 1;
            tgt = cur + 4 + ((int)((op & 4095) ^ 2048) - 2048) * 2;
            break;
        case 11:
            br = 1;
            pr = cur + 4;
            tgt = cur + 4 + ((int)((op & 4095) ^ 2048) - 2048) * 2;
            break;
        case 12:
            if (n == 7)
                R[0] = (cur & ~3u) + 4 + (op & 255) * 4;
            else if (n == 10)
                R[0] ^= op & 255;
            else if (n == 8)
                T = !(R[0] & (op & 255));
            else if (n == 9)
                R[0] &= op & 255;
            else if (n == 11)
                R[0] |= op & 255;
            else if (n == 3) {
                switch (R[3]) {
                    case 1:
                        if (getenv("SIMSTATS"))
                            fprintf(stderr, "[sim] %llu instructions, %u bytes of stack\n",
                                    (unsigned long long)count, BASE + SIZE - 16 - low_sp);
                        exit(R[4]);
                    case 3:
                        R[0] = read(R[4], at(R[5], 1), R[6]);
                        break;
                    case 4:
                        R[0] = write(R[4], at(R[5], 1), R[6]);
                        break;
                    case 5:
                        R[0] = open((char *)at(R[4], 1),
                                    (R[5] & 3) | (R[5] & 64 ? O_CREAT : 0) |
                                        (R[5] & 512 ? O_TRUNC : 0),
                                    R[6]);
                        break;
                    case 6:
                        R[0] = R[4] > 2 ? close(R[4]) : 0;
                        break;
                    case 7:
                        R[0] = unlink((char *)at(R[4], 1));
                        break;
                    case 8:
                        R[0] = lseek(R[4], (int32_t)R[5], R[6]);
                        break;
                    default:
                        bad(op);
                }
            } else
                bad(op);
            break;
        case 14:
            R[n] = i8;
            break;
        default:
            bad(op);
    }
    if (br) {
        if (slot)
            bad(op);
        step(next, 1);
        pc = tgt;
        return;
    }
    if (!slot)
        pc = next;
}
int main(int argc, char **argv)
{
    if (argc < 2) {
        fprintf(stderr, "usage: sh4sim prog.bin [args]\n");
        return 2;
    }
    memset(M, 0xAA, SIZE); /* poison RAM: startup must clear bss itself */
    FILE *f = fopen(argv[1], "rb");
    if (!f) {
        perror(argv[1]);
        return 2;
    }
    if (!fread(M, 1, SIZE / 2, f))
        return 2;
    fclose(f);
    uint32_t sp = BASE + SIZE - 16, av[32];
    int c = argc - 1;
    for (int i = 0; i < c; i++) {
        int l = strlen(argv[i + 1]) + 1;
        sp -= (l + 3) & ~3;
        memcpy(at(sp, 1), argv[i + 1], l);
        av[i] = sp;
    }
    sp -= 4 * (c + 1);
    for (int i = 0; i <= c; i++)
        wr(sp + 4 * i, 4, i < c ? av[i] : 0);
    R[4] = c;
    R[5] = sp;
    R[15] = sp - 16;
    pc = BASE;
    for (;;)
        step(pc, 0);
}
