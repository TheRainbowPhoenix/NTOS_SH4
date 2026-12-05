/* printf and scanf engines. The "..." entry points (nsys.c) hand over their arguments as one
 * array: a[0] is the first fixed argument. Floats and doubles are both 32-bit values. */
#include <stdio.h>
#include <string.h>
#include <stdlib.h>
#include <ctype.h>
#include "sys.h"

struct sink {
    char *buffer;
    int capacity; /* bytes of buffer; < 0: unlimited */
    int count;
    FILE *file;
};
static void put(struct sink *s, int c)
{
    if (s->file)
        fputc(c, s->file);
    else if (s->capacity < 0 || s->count < s->capacity - 1)
        s->buffer[s->count] = c;
    s->count++;
}
static void put_padding(struct sink *s, int c, int n)
{
    for (; n > 0; n--)
        put(s, c);
}
/* one field: sign/prefix, zeros, body, then spaces on the right */
static void put_field(struct sink *s, char *prefix, int zeros, char *body, int length, int width, int left, int zero_pad)
{
    int total = strlen(prefix) + zeros + length;
    int i;
    if (!left && !zero_pad)
        put_padding(s, ' ', width - total);
    for (i = 0; prefix[i]; i++)
        put(s, prefix[i]);
    if (!left && zero_pad)
        put_padding(s, '0', width - total);
    put_padding(s, '0', zeros);
    for (i = 0; i < length; i++)
        put(s, body[i]);
    if (left)
        put_padding(s, ' ', width - total);
}

/* ---- exact decimal digits of a float: value = digits[0..n) with the point after `point` digits ---- */
#define DIGITS_MAX 240
static int float_digits(unsigned bits, char *digits, int *point)
{
    int e = (bits >> 23) & 255;
    unsigned m = bits & 0x7FFFFFu;
    char big[DIGITS_MAX];
    int n = 0;
    int i;
    int k;
    int v;
    int carry;
    if (!e) {
        digits[0] = 0;
        *point = 1;
        return 1;
    }
    m |= 0x800000u;
    e -= 150;
    while (m) {
        big[n++] = m % 10;
        m /= 10;
    }
    if (e >= 0) {
        for (k = 0; k < e; k++) {
            carry = 0;
            for (i = 0; i < n; i++) {
                v = big[i] * 2 + carry;
                big[i] = v % 10;
                carry = v / 10;
            }
            if (carry)
                big[n++] = carry;
        }
        *point = n;
    } else {
        for (k = 0; k < -e; k++) {
            carry = 0;
            for (i = 0; i < n; i++) {
                v = big[i] * 5 + carry;
                big[i] = v % 10;
                carry = v / 10;
            }
            while (carry) {
                big[n++] = carry % 10;
                carry /= 10;
            }
        }
        *point = n + e;
    }
    for (i = 0; i < n; i++)
        digits[i] = big[n - 1 - i];
    return n;
}
/* keep the first `keep` digits, rounding half to even; returns the new count (may add a digit) */
static int round_digits(char *d, int n, int keep, int *point)
{
    int up = 0;
    int i;
    int rest = 0;
    if (keep >= n)
        return n;
    if (keep < 0) {
        d[0] = 0;
        *point = 1 - 0;
        return 0;
    }
    for (i = keep + 1; i < n; i++)
        if (d[i])
            rest = 1;
    if (d[keep] > 5 || (d[keep] == 5 && (rest || (keep && (d[keep - 1] & 1)))))
        up = 1;
    n = keep;
    if (up) {
        for (i = keep - 1; i >= 0; i--) {
            if (d[i] < 9) {
                d[i]++;
                break;
            }
            d[i] = 0;
        }
        if (i < 0) {
            for (i = keep; i > 0; i--)
                d[i] = d[i - 1];
            d[0] = 1;
            n = keep + 1;
            if (keep)
                d[keep] = 0;
            (*point)++;
        }
    }
    return n;
}
static void format_float(struct sink *s, unsigned bits, int conv, int precision, int width, int left, int zero_pad,
                         int plus, int space, int alt)
{
    char d[DIGITS_MAX + 8];
    char text[300];
    char prefix[2];
    int n;
    int point;
    int len = 0;
    int i;
    int exponent;
    int style = conv | 32;
    int upper = conv < 'a';
    int e = (bits >> 23) & 255;
    prefix[0] = 0;
    prefix[1] = 0;
    if (bits >> 31)
        prefix[0] = '-';
    else if (plus)
        prefix[0] = '+';
    else if (space)
        prefix[0] = ' ';
    if (e == 255) {
        char *t = (bits & 0x7FFFFFu) ? (upper ? "NAN" : "nan") : (upper ? "INF" : "inf");
        put_field(s, prefix, 0, t, 3, width, left, 0);
        return;
    }
    if (precision < 0)
        precision = 6;
    n = float_digits(bits, d, &point);
    if (style == 'g') {
        int p = precision ? precision : 1;
        if (d[0] || n > 1) {
            n = round_digits(d, n, p, &point);
        }
        exponent = point - 1;
        if (!d[0] && n == 1)
            exponent = 0;
        if (exponent < -4 || exponent >= p) {
            style = 'e';
            precision = p - 1;
        } else {
            style = 'f';
            precision = p - 1 - exponent;
        }
        if (!alt) {
            /* trailing zeros of the digits go away: reduce the precision to what is significant */
            int significant = n;
            while (significant > 1 && d[significant - 1] == 0)
                significant--;
            if (style == 'f') {
                int decimals = significant - point;
                if (decimals < 0)
                    decimals = 0;
                if (decimals < precision)
                    precision = decimals;
            } else if (significant - 1 < precision)
                precision = significant - 1;
        }
    }
    if (style == 'f') {
        n = round_digits(d, n, point + precision, &point);
        if (point <= 0)
            text[len++] = '0';
        else
            for (i = 0; i < point; i++)
                text[len++] = '0' + (i < n ? d[i] : 0);
        if (precision || alt)
            text[len++] = '.';
        for (i = 0; i < precision; i++) {
            text[len++] = '0' + (point + i >= 0 && point + i < n ? d[point + i] : 0);
        }
    } else {
        if (!d[0] && n == 1) {
            point = 1;
            n = 1;
        } else
            n = round_digits(d, n, precision + 1, &point);
        exponent = point - 1;
        text[len++] = '0' + d[0];
        if (precision || alt)
            text[len++] = '.';
        for (i = 1; i <= precision; i++)
            text[len++] = '0' + (i < n ? d[i] : 0);
        text[len++] = upper ? 'E' : 'e';
        text[len++] = exponent < 0 ? '-' : '+';
        if (exponent < 0)
            exponent = -exponent;
        if (exponent >= 100)
            text[len++] = '0' + exponent / 100;
        text[len++] = '0' + exponent / 10 % 10;
        text[len++] = '0' + exponent % 10;
    }
    put_field(s, prefix, 0, text, len, width, left, zero_pad);
}

static int do_format(struct sink *s, const char *f, const int *args)
{
    int next = 0;
    char text[40];
    int c;
    int left;
    int plus;
    int space;
    int alt;
    int zero;
    int width;
    int precision;
    int longs;
    int len;
    int digits;
    int radix;
    int negative;
    int zeros;
    unsigned v;
    char *prefix;
    char *str;
    while ((c = *f++)) {
        if (c != '%') {
            put(s, c);
            continue;
        }
        left = plus = space = alt = zero = 0;
        for (;; f++) {
            if (*f == '-')
                left = 1;
            else if (*f == '+')
                plus = 1;
            else if (*f == ' ')
                space = 1;
            else if (*f == '#')
                alt = 1;
            else if (*f == '0')
                zero = 1;
            else
                break;
        }
        width = 0;
        precision = -1;
        if (*f == '*') {
            width = args[next++];
            f++;
            if (width < 0) {
                left = 1;
                width = -width;
            }
        } else
            while (isdigit(*f))
                width = width * 10 + *f++ - '0';
        if (*f == '.') {
            f++;
            precision = 0;
            if (*f == '*') {
                precision = args[next++];
                f++;
            } else
                while (isdigit(*f))
                    precision = precision * 10 + *f++ - '0';
        }
        longs = 0;
        while (*f == 'l' || *f == 'h' || *f == 'L' || *f == 'F' || *f == 'N')
            longs += *f++ == 'l';
        c = *f ? *f++ : 0;
        if (c == '%') {
            put(s, '%');
        } else if (c == 'c') {
            text[0] = args[next++];
            put_field(s, "", 0, text, 1, width, left, 0);
        } else if (c == 's') {
            str = (char *)args[next++];
            if (!str)
                str = "(null)";
            len = strlen(str);
            if (precision >= 0 && len > precision)
                len = precision;
            put_field(s, "", 0, str, len, width, left, 0);
        } else if (c == 'd' || c == 'i' || c == 'u' || c == 'x' || c == 'X' || c == 'o' || c == 'p') {
            v = args[next++];
            negative = 0;
            prefix = "";
            radix = c == 'o' ? 8 : (c == 'u' || c == 'd' || c == 'i') ? 10 : 16;
            if ((c == 'd' || c == 'i') && (int)v < 0) {
                negative = 1;
                v = 0 - v;
            }
            if (c == 'p') {
                alt = 1;
                c = 'x';
            }
            len = 0;
            do {
                text[len++] = ((c == 'X' ? "0123456789ABCDEF" : "0123456789abcdef"))[v % radix];
                v /= radix;
            } while (v);
            for (digits = 0; digits < len / 2; digits++) {
                zeros = text[digits];
                text[digits] = text[len - 1 - digits];
                text[len - 1 - digits] = zeros;
            }
            if (negative)
                prefix = "-";
            else if ((c == 'd' || c == 'i') && plus)
                prefix = "+";
            else if ((c == 'd' || c == 'i') && space)
                prefix = " ";
            else if (alt && radix == 16 && !(len == 1 && text[0] == '0'))
                prefix = c == 'X' ? "0X" : "0x";
            else if (alt && radix == 8 && text[0] != '0')
                prefix = "0";
            zeros = precision > len ? precision - len : 0;
            put_field(s, prefix, zeros, text, len, width, left, zero && precision < 0);
        } else if (c == 'f' || c == 'e' || c == 'g' || c == 'E' || c == 'G') {
            format_float(s, args[next++], c, precision, width, left, zero, plus, space, alt);
        } else if (c == 'n') {
            *(int *)args[next++] = s->count;
        } else {
            put(s, '%');
            if (c)
                put(s, c);
        }
    }
    return s->count;
}
static int format_to_buffer(char *buffer, int capacity, const char *f, const int *args)
{
    struct sink s;
    int n;
    s.buffer = buffer;
    s.capacity = capacity;
    s.count = 0;
    s.file = 0;
    n = do_format(&s, f, args);
    if (capacity < 0)
        buffer[n] = 0;
    else if (capacity > 0)
        buffer[n < capacity - 1 ? n : capacity - 1] = 0;
    return n;
}
static int format_to_file(FILE *file, const char *f, const int *args)
{
    struct sink s;
    s.buffer = 0;
    s.capacity = 0;
    s.count = 0;
    s.file = file;
    return do_format(&s, f, args);
}
int printf_args(const int *a) { return format_to_file(stdout, (const char *)a[0], a + 1); }
int fprintf_args(const int *a) { return format_to_file((FILE *)a[0], (const char *)a[1], a + 2); }
int sprintf_args(const int *a) { return format_to_buffer((char *)a[0], -1, (const char *)a[1], a + 2); }
static int scan_text(const char *text, const char *f, const int *args);
#ifdef __GNUC__   /* gcc builds (JAVA.EXE): lib/jrt/jrt_fmt.c has the real va_list forms and calls these */
#define vprintf _neptune_vprintf
#define vfprintf _neptune_vfprintf
#define vsprintf _neptune_vsprintf
#define vsnprintf _neptune_vsnprintf
#define vsscanf _neptune_vsscanf
#endif
/* the v... forms take the va_list of a "..." function: a pointer to its argument words */
int vprintf(const char *f, char *ap) { return format_to_file(stdout, f, (const int *)ap); }
int vfprintf(FILE *fp, const char *f, char *ap) { return format_to_file(fp, f, (const int *)ap); }
int vsprintf(char *b, const char *f, char *ap) { return format_to_buffer(b, -1, f, (const int *)ap); }
int vsnprintf(char *b, size_t n, const char *f, char *ap) { return format_to_buffer(b, n, f, (const int *)ap); }
int vsscanf(const char *s, const char *f, char *ap) { return scan_text(s, f, (const int *)ap); }
int snprintf_args(const int *a) { return format_to_buffer((char *)a[0], a[1], (const char *)a[2], a + 3); }

/* ---- scanf ---- */
struct source {
    const char *text;
    FILE *file;
    int count; /* characters taken */
    int peeked;
};
static int peek(struct source *s)
{
    if (s->peeked == -2)
        s->peeked = s->file ? fgetc(s->file) : (*s->text ? (unsigned char)*s->text : -1);
    return s->peeked;
}
static void take(struct source *s)
{
    if (peek(s) >= 0) {
        if (!s->file)
            s->text++;
        s->count++;
    }
    s->peeked = -2;
}
static void finish(struct source *s)
{
    if (s->file && s->peeked >= 0)
        ungetc(s->peeked, s->file);
}
static int skip_space(struct source *s)
{
    while (isspace(peek(s)))
        take(s);
    return peek(s);
}
static int do_scan(struct source *s, const char *f, const int *args)
{
    int next = 0;
    int assigned = 0;
    int c;
    int suppress;
    int width;
    int longs;
    int radix;
    int negative;
    int digits;
    unsigned v;
    char text[80];
    int n;
    char *dest;
    int set[256];
    int invert;
    s->peeked = -2;
    while ((c = *f++)) {
        if (isspace(c)) {
            skip_space(s);
            continue;
        }
        if (c != '%') {
            if (peek(s) != c)
                break;
            take(s);
            continue;
        }
        suppress = 0;
        if (*f == '*') {
            suppress = 1;
            f++;
        }
        width = 0;
        while (isdigit(*f))
            width = width * 10 + *f++ - '0';
        if (!width)
            width = 1000000;
        longs = 0;
        while (*f == 'l' || *f == 'h' || *f == 'L')
            longs += *f++ == 'l';
        c = *f ? *f++ : 0;
        if (c == '%') {
            if (skip_space(s) != '%')
                break;
            take(s);
        } else if (c == 'd' || c == 'i' || c == 'u' || c == 'x' || c == 'X' || c == 'o') {
            skip_space(s);
            negative = 0;
            radix = c == 'x' || c == 'X' ? 16 : c == 'o' ? 8 : 10;
            if (peek(s) == '-' || peek(s) == '+') {
                negative = peek(s) == '-';
                take(s);
                width--;
            }
            v = 0;
            digits = 0;
            if (c == 'i' && peek(s) == '0') {
                take(s);
                width--;
                digits = 1;
                radix = 8;
                if (peek(s) == 'x' || peek(s) == 'X') {
                    take(s);
                    width--;
                    radix = 16;
                    digits = 0;
                }
            }
            while (width > 0) {
                n = peek(s);
                n = isdigit(n) ? n - '0' : isxdigit(n) && radix == 16 ? tolower(n) - 'a' + 10 : 99;
                if (n >= radix)
                    break;
                v = v * radix + n;
                take(s);
                width--;
                digits++;
            }
            if (!digits)
                break;
            if (!suppress) {
                dest = (char *)args[next++];
                if (negative)
                    v = 0 - v;
                if (longs == 0 && f[-2] == 'h')
                    *(short *)dest = v;
                else
                    *(int *)dest = v;
                assigned++;
            }
        } else if (c == 'f' || c == 'e' || c == 'g' || c == 'E' || c == 'G') {
            skip_space(s);
            n = 0;
            while (width-- > 0 && n < 78) {
                int p = peek(s);
                if (isdigit(p) || p == '.' || p == '-' || p == '+' || p == 'e' || p == 'E') {
                    text[n++] = p;
                    take(s);
                } else
                    break;
            }
            text[n] = 0;
            if (!n || !(isdigit(text[0]) || text[0] == '.' || text[0] == '-' || text[0] == '+'))
                break;
            if (!suppress) {
                double d = atof(text);
                dest = (char *)args[next++];
                *(float *)dest = d;
                assigned++;
            }
        } else if (c == 's') {
            skip_space(s);
            if (peek(s) < 0)
                break;
            dest = suppress ? 0 : (char *)args[next++];
            n = 0;
            while (width-- > 0 && peek(s) >= 0 && !isspace(peek(s))) {
                if (dest)
                    dest[n] = peek(s);
                n++;
                take(s);
            }
            if (dest) {
                dest[n] = 0;
                assigned++;
            }
        } else if (c == 'c') {
            if (width == 1000000)
                width = 1;
            if (peek(s) < 0)
                break;
            dest = suppress ? 0 : (char *)args[next++];
            n = 0;
            while (width-- > 0 && peek(s) >= 0) {
                if (dest)
                    dest[n] = peek(s);
                n++;
                take(s);
            }
            if (dest)
                assigned++;
        } else if (c == '[') {
            invert = *f == '^';
            if (invert)
                f++;
            memset(set, 0, sizeof(set));
            if (*f == ']')
                set[*f++] = 1;
            while (*f && *f != ']') {
                if (f[1] == '-' && f[2] && f[2] != ']') {
                    for (n = (unsigned char)f[0]; n <= (unsigned char)f[2]; n++)
                        set[n] = 1;
                    f += 3;
                } else
                    set[(unsigned char)*f++] = 1;
            }
            if (*f)
                f++;
            dest = suppress ? 0 : (char *)args[next++];
            n = 0;
            while (width-- > 0 && peek(s) >= 0 && set[peek(s)] != invert) {
                if (dest)
                    dest[n] = peek(s);
                n++;
                take(s);
            }
            if (!n)
                break;
            if (dest) {
                dest[n] = 0;
                assigned++;
            }
        } else if (c == 'n') {
            *(int *)args[next++] = s->count;
        } else
            break;
    }
    finish(s);
    if (!assigned && peek(s) < 0 && s->count == 0)
        return -1;
    return assigned;
}
static int scan_text(const char *text, const char *f, const int *args)
{
    struct source s;
    s.text = text;
    s.file = 0;
    s.count = 0;
    return do_scan(&s, f, args);
}
static int scan_file(FILE *file, const char *f, const int *args)
{
    struct source s;
    s.text = 0;
    s.file = file;
    s.count = 0;
    return do_scan(&s, f, args);
}
int sscanf_args(const int *a) { return scan_text((const char *)a[0], (const char *)a[1], a + 2); }
int fscanf_args(const int *a) { return scan_file((FILE *)a[0], (const char *)a[1], a + 2); }
int scanf_args(const int *a) { return scan_file(stdin, (const char *)a[0], a + 1); }
