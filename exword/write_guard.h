/* Which paths a guest EXE may create, write or delete: only plain files that are
 * direct children of the folder holding the add-in's content, and never the add-in
 * itself or its installer metadata. Header-only so it can be tested on a PC. */
#ifndef NTOS_EXWORD_WRITE_GUARD_H
#define NTOS_EXWORD_WRITE_GUARD_H
static inline char ntos_exword_lower(char c)
{
    return c >= 'A' && c <= 'Z' ? (char)(c - 'A' + 'a') : c;
}
static inline int ntos_exword_ends_with(const char *name, const char *suffix)
{
    unsigned n = 0u, s = 0u;
    while (name[n])
        ++n;
    while (suffix[s])
        ++s;
    if (n < s)
        return 0;
    for (unsigned i = 0u; i < s; ++i)
        if (ntos_exword_lower(name[n - s + i]) != suffix[i])
            return 0;
    return 1;
}
static inline int ntos_exword_writable_path(const char *root, const char *path)
{
    if (!root || !root[0] || !path)
        return 0;
    unsigned i = 0u;
    while (root[i] && path[i] == root[i])
        ++i;
    if (root[i] || path[i] != '\\')
        return 0;
    const char *leaf = path + i + 1u;
    if (!leaf[0] || leaf[0] == '.')
        return 0;
    for (unsigned k = 0u; leaf[k]; ++k)
        if (leaf[k] == '\\' || leaf[k] == '/' || leaf[k] == ':' || leaf[k] == '*' ||
            leaf[k] == '?' || (unsigned char)leaf[k] < 32u)
            return 0;
    return !ntos_exword_ends_with(leaf, ".d01") && !ntos_exword_ends_with(leaf, ".htm") &&
           !ntos_exword_ends_with(leaf, ".cji");
}
#endif
