/* PE structures are little-endian; the code and data they carry are
 * big-endian SH4, so fix-ups are applied to native words. */
#include <peload.h>
#include <rtl.h>

static ULONG le16(const UCHAR *p) { return p[0] | (p[1] << 8); }
static ULONG le32(const UCHAR *p) { return le16(p) | ((ULONG)le16(p + 2) << 16); }

static const UCHAR *nt_header(const UCHAR *f, ULONG len)
{
    if (len < 0x100 || f[0] != 'M' || f[1] != 'Z') return 0;
    ULONG off = le32(f + 0x3C);
    if (off > len - 0xF8 || memcmp(f + off, "PE\0\0", 4)) return 0;
    if (le16(f + off + 4) != 0x01A8 || le16(f + off + 24) != 0x010B) return 0;
    return f + off;
}
ULONG pe_image_size(const void *file, ULONG length)
{
    const UCHAR *nt = nt_header(file, length);
    return nt ? le32(nt + 24 + 56) : 0;
}
/* One bit per page of the image, set for the pages the file fills (headers, section data); the others are .bss */
ULONG pe_image_live(const void *file, ULONG length, UCHAR *map, ULONG mapBytes)
{
    const UCHAR *f = file, *nt = nt_header(f, length);
    if (!nt) return 0;
    const UCHAR *opt = nt + 24, *sec = opt + le16(nt + 20);
    ULONG size = le32(opt + 56), hdr = le32(opt + 60), nsec = le16(nt + 6), pages = (size + 0xFFF) >> 12, live = 0;
    if (pages > mapBytes * 8) return 0;
    memset(map, 0, mapBytes);
    if ((ULONG)(sec - f) + nsec * 40 > length) { memset(map, 0xFF, mapBytes); return pages; }
    for (ULONG i = 0; i < nsec + 1; i++, sec += 40) {
        ULONG va = i ? le32(sec - 40 + 12) : 0, raw = i ? le32(sec - 40 + 16) : hdr;
        if (!raw) continue;
        for (ULONG pg = va >> 12; pg <= (va + raw - 1) >> 12 && pg < pages; pg++) map[pg >> 3] |= (UCHAR)(1u << (pg & 7));
    }
    for (ULONG pg = 0; pg < pages; pg++) live += (map[pg >> 3] >> (pg & 7)) & 1;
    return live;
}
int pe_section(const void *file, ULONG length, ULONG index, ULONG *rva, ULONG *size, int *writable)
{
    const UCHAR *f = file, *nt = nt_header(f, length);
    if (!nt || index >= le16(nt + 6)) return 0;
    const UCHAR *sec = nt + 24 + le16(nt + 20) + 40 * index;
    if ((ULONG)(sec - f) + 40 > length) return 0;
    *size = le32(sec + 8);
    *rva = le32(sec + 12);
    *writable = (le32(sec + 36) & 0x80000000u) != 0;
    return 1;
}
ULONG_PTR pe_export(ULONG_PTR base, const char *name)
{
    const UCHAR *b = (const UCHAR *)base;
    const UCHAR *nt = b + le32(b + 0x3C);
    ULONG dir = le32(nt + 24 + 96);
    if (!dir) return 0;
    const UCHAR *e = b + dir;
    ULONG count = le32(e + 24);
    const UCHAR *funcs = b + le32(e + 28), *names = b + le32(e + 32), *ords = b + le32(e + 36);
    for (ULONG i = 0; i < count; i++)
        if (!strcmp((const char *)b + le32(names + 4 * i), name))
            return base + le32(funcs + 4 * le16(ords + 2 * i));
    return 0;
}
static NTSTATUS load(const void *header, ULONG headerLength, ULONG length, void *dest,
                     PE_RESOLVE resolve, void *ctx, ULONG_PTR *entry,
                     const UCHAR *map, PE_READ read, void *readCtx)
{
    const UCHAR *f = header, *nt = nt_header(f, headerLength);
    UCHAR *d = dest;
    if (!nt) return STATUS_INVALID_IMAGE_FORMAT;
    const UCHAR *opt = nt + 24;
    ULONG nsec = le16(nt + 6), size = le32(opt + 56), preferred = le32(opt + 28);
    const UCHAR *sec = opt + le16(nt + 20);
    ULONG hdr = le32(opt + 60);
    if ((ULONG)(sec - f) + nsec * 40 > headerLength || !size ||
        hdr > size || hdr > length || hdr < (ULONG)(sec - f) + nsec * 40 ||
        le32(opt + 16) >= size)
        return STATUS_INVALID_IMAGE_FORMAT;
    /* Reject invalid section offsets before touching destination memory. */
    for (ULONG i = 0; i < nsec; i++) {
        const UCHAR *s = sec + i * 40;
        ULONG va = le32(s + 12), raw = le32(s + 16), at = le32(s + 20);
        if (va > size || raw > size - va || at > length || raw > length - at)
            return STATUS_INVALID_IMAGE_FORMAT;
    }

    if (!map) memset(d, 0, size);
    else    /* the pages that are not in the map are the caller's own zero pages: leave them alone (and untouched) */
        for (ULONG pg = 0; pg < (size + 0xFFF) >> 12; pg++)
            if ((map[pg >> 3] >> (pg & 7)) & 1) memset(d + pg * 4096, 0, 4096);
    if (hdr <= headerLength) memcpy(d, f, hdr);
    else {
        if (!read) return STATUS_INVALID_IMAGE_FORMAT;
        NTSTATUS st = read(readCtx, 0, d, hdr);
        if (!NT_SUCCESS(st)) return st;
    }
    for (ULONG i = 0; i < nsec; i++, sec += 40) {
        ULONG va = le32(sec + 12), raw = le32(sec + 16), at = le32(sec + 20);
        if (va > size || raw > size - va || at > length || raw > length - at)
            return STATUS_INVALID_IMAGE_FORMAT;
        if (raw) {
            if (read) {
                NTSTATUS st = read(readCtx, at, d + va, raw);
                if (!NT_SUCCESS(st)) return st;
            } else memcpy(d + va, f + at, raw);
        }
    }

    ULONG rel = le32(opt + 96 + 5 * 8), rel_len = le32(opt + 96 + 5 * 8 + 4);
    ULONG delta = (ULONG)(ULONG_PTR)d - preferred;
    for (ULONG off = 0; delta && off + 8 <= rel_len;) {
        const UCHAR *block = d + rel + off;
        ULONG page = le32(block), bytes = le32(block + 4);
        if (bytes < 8) break;
        for (ULONG j = 8; j + 2 <= bytes; j += 2) {
            ULONG e = le16(block + j);
            if ((e >> 12) != 3) continue;
            ULONG at = page + (e & 0xFFF);
            if (at + 4 > size) return STATUS_INVALID_IMAGE_FORMAT;
            *(ULONG *)(d + at) += delta;
        }
        off += bytes;
    }

    ULONG imp = le32(opt + 96 + 8);
    for (const UCHAR *desc = d + imp; imp && le32(desc + 12); desc += 20) {
        const char *module = (const char *)d + le32(desc + 12);
        const UCHAR *names = d + le32(desc);
        ULONG *iat = (ULONG *)(d + le32(desc + 16));
        for (ULONG i = 0; le32(names + 4 * i); i++) {
            const char *name = (const char *)d + le32(names + 4 * i) + 2;
            ULONG_PTR target = resolve ? resolve(ctx, module, name) : 0;
            if (!target) return STATUS_ENTRYPOINT_NOT_FOUND;
            iat[i] = (ULONG)target;
        }
    }
    *entry = (ULONG_PTR)d + le32(opt + 16);
    return STATUS_SUCCESS;
}
NTSTATUS pe_load(const void *file, ULONG length, void *dest, PE_RESOLVE resolve, void *ctx, ULONG_PTR *entry)
{
    return load(file, length, length, dest, resolve, ctx, entry, 0, 0, 0);
}
/* the pages outside `map` (see pe_image_live) are already zero: only the others are cleared */
NTSTATUS pe_load_live(const void *file, ULONG length, void *dest, PE_RESOLVE resolve, void *ctx, ULONG_PTR *entry,
                      const UCHAR *map)
{
    return load(file, length, length, dest, resolve, ctx, entry, map, 0, 0);
}

NTSTATUS pe_load_stream(const void *header, ULONG headerLength, ULONG fileLength,
                        void *dest, PE_RESOLVE resolve, void *ctx, ULONG_PTR *entry,
                        const UCHAR *map, PE_READ read, void *readCtx)
{
    if (!read || headerLength > fileLength) return STATUS_INVALID_PARAMETER;
    return load(header, headerLength, fileLength, dest, resolve, ctx, entry,
                map, read, readCtx);
}
