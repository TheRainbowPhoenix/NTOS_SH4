/* The SYSTEM hive is a small text file:  [Key\Sub]  then  Name=Value
 * Shared by ntldr (to pick boot drivers) and Cm (to build the key tree). */
#include <hive.h>
#include <rtl.h>

static void copy_trim(char *d, ULONG cap, const char *s, const char *e)
{
    while (e > s && (e[-1] == '\r' || e[-1] == ' ')) e--;
    ULONG n = (ULONG)(e - s);
    if (n >= cap) n = cap - 1;
    memcpy(d, s, n);
    d[n] = 0;
}
void hive_parse(const char *text, ULONG size, HIVE_CALLBACK cb, void *ctx)
{
    char key[96] = "", name[32], value[96];
    const char *p = text, *end = text + size;
    while (p < end) {
        const char *eol = p;
        while (eol < end && *eol != '\n') eol++;
        if (*p == '[') {
            const char *close = p + 1;
            while (close < eol && *close != ']') close++;
            copy_trim(key, sizeof(key), p + 1, close);
            cb(ctx, key, 0, 0);
        } else if (*p != ';') {
            const char *eq = p;
            while (eq < eol && *eq != '=') eq++;
            if (eq < eol) {
                copy_trim(name, sizeof(name), p, eq);
                copy_trim(value, sizeof(value), eq + 1, eol);
                cb(ctx, key, name, value);
            }
        }
        p = eol + 1;
    }
}
int hive_list_contains(const char *list, const char *item)
{
    ULONG n = (ULONG)strlen(item);
    while (*list) {
        const char *e = list;
        while (*e && *e != ',') e++;
        if ((*list == '*' && e == list + 1) || ((ULONG)(e - list) == n && !memcmp(list, item, n))) return 1;
        list = *e ? e + 1 : e;
    }
    return 0;
}
